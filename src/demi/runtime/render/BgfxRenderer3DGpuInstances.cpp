#include "demi/runtime/profiling/RuntimeProfiler.h"
#include "demi/runtime/render/BgfxRenderer3D.h"
#include "demi/runtime/render/bgfx3d/ModelLodSampling3D.h"
#include "demi/runtime/render/bgfx3d/PreparedMeshDraw3D.h"
#include "demi/runtime/scene/components/3dcomponents/MeshRendererComponent.h"
#include "demi/runtime/terrain/TerrainScatterBatches.h"
#include <algorithm>

namespace demi::runtime::render {
bool BgfxRenderer3D::prepareGpuFarInstances(const World &world,
                                            std::string &error) {
  std::vector<GpuFarInstanceSource3D> inputs;
  if (gpuFarInstances_.enabled()) {
    for (const auto &source :
         instancePreparation_.worldSources(world, &extractionJobs_)) {
      if (!source.instances || !source.mesh || !source.transform ||
          !source.entity->enabled ||
          source.instances->transforms().size() < 256 ||
          !opaqueInstanceSourceEligible(source)) {
        continue;
      }
      const auto *foliage = source.entity->component<TerrainScatterBatch>();
      if (foliage && foliage->hierarchical) {
        // Canopy selection owns its source/prototype/tile partition until GPU
        // hierarchy traversal replaces that boundary in the next stage.
        continue;
      }
      const auto &mesh = *source.mesh;
      if (mesh.lowLodModel.empty() || !(mesh.lowLodDistance > 0)) {
        continue;
      }
      const float farBegin = settledLowModelDistance3D(mesh, false);
      if (mesh.cullDistance > 0 && mesh.cullDistance <= farBegin) {
        continue;
      }
      const auto low = modelMeshes_.find(mesh.lowLodModel);
      if (low == modelMeshes_.end()) {
        continue;
      }
      const auto &sections = low->second->materialSections;
      if (mesh.material.empty() && sections && sections->sections.size() > 1) {
        // One compacted stream/command per source. Multi-surface streams need
        // a shared command-range finalizer rather than repeating compaction.
        continue;
      }
      const auto geometry = instanceSourceGeometry3D(
          *source.entity,
          [this](std::string_view model) { return modelBounds(model); },
          &materials_);
      if (!geometry.bounds) {
        continue;
      }
      inputs.push_back({source.entity->id, source.instances, *source.transform,
                        mesh.size, *geometry.bounds, geometry.windExpansion,
                        farBegin});
    }
  }
  return gpuFarInstances_.prepare(world.entities.componentRegistry().identity(),
                                  inputs, error);
}

bool BgfxRenderer3D::submitGpuFarInstances(
    const SceneVisibility3D &visibility, const BgfxCameraFrame3D &frame,
    std::span<const DrawUniformValue> lighting, ProgramHandle defaultProgram,
    ProgramHandle pbrProgram, bool depthOnly, bool overdraw,
    MeshSubmissionStatistics &statistics, std::string &error) {
  ProfileScope scope("Renderer3D.gpu_far.submit");
  std::size_t candidateInstances = 0;
  for (const auto &selection : visibility.gpuFarSources) {
    const auto *entity = selection.entity;
    auto *stream = gpuFarInstances_.stream(entity->id);
    if (!stream) {
      error = "GPU far-instance ownership changed during a presentation";
      return false;
    }
    const auto &mesh = *entity->component<MeshRendererComponent>();
    const auto found = modelMeshes_.find(mesh.lowLodModel);
    if (found == modelMeshes_.end()) {
      error = "Missing GPU far-instance geometry: " + mesh.lowLodModel;
      return false;
    }
    const auto &geometry = found->second->gpu;
    const auto &sections = found->second->materialSections;
    std::string_view materialId = mesh.material;
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = geometry.indexCount();
    if (materialId.empty() && sections && !sections->sections.empty()) {
      const auto &section = sections->sections.front();
      materialId = section.material;
      firstIndex = section.firstIndex;
      indexCount = section.indexCount;
    }
    const auto *material = materials_.find(materialId);
    const auto light = modelUnlit_.find(mesh.lowLodModel);
    const bool unlit = (light != modelUnlit_.end() && light->second) ||
                       (material && material->unlit);
    const bool pbr = usesMeshPbrSurface3D(material, mesh);
    if (pbr && !pbrProgram) {
      error = "GPU far-instance PBR program is unavailable";
      return false;
    }
    PreparedMeshDraw3D prepared(mesh, material, {}, unlit, depthOnly, overdraw,
                                pbr ? pbrProgram : defaultProgram);
    const auto &textureId = mesh.texture.empty() && material
                                ? material->albedoTexture
                                : mesh.texture;
    const auto texture = materialTexture(textureId, ImageMipSemantic::Color);
    if (!textureId.empty() && !texture.handle) {
      error = "Missing GPU far-instance texture: " + textureId;
      return false;
    }
    prepared.metalRough[3] = texture.handle && !texture.srgbDecoded ? 1.F : 0.F;
    if (!gpuFarInstances_.dispatch(
            commands_, entity->id, frame,
            visibility.gpuFarLodPosition.value_or(
                frame.lodPosition.value_or(frame.position)),
            selection.minimumDistance, mesh.cullDistance, indexCount,
            firstIndex, error)) {
      return false;
    }
    if (!meshPbr_.prepare(material, mesh, whiteTexture_, 1.F, error)) {
      return false;
    }
    std::vector<DrawUniformValue> uniforms;
    prepared.fillUniforms(lighting, material, uniforms);
    if (!geometry.drawGpuInstanced(
            meshPbr_, frame.viewId, prepared.program,
            texture.handle ? texture.handle : whiteTexture_, meshSampler_,
            stream->instances(), stream->indirect(), prepared.state, error,
            uniforms)) {
      return false;
    }
    ++statistics.draws;
    candidateInstances += stream->count();
    // Visibility is GPU-owned. Do not report the allocation capacity as an
    // exact visible-copy/triangle count or synchronously read counters back.
  }
  const auto viewPrefix =
      "Renderer3D.gpu_far.view." + std::to_string(frame.viewId) + ".";
  RuntimeProfiler::setGauge(viewPrefix + "sources",
                            visibility.gpuFarSources.size());
  RuntimeProfiler::setGauge(viewPrefix + "dispatches",
                            visibility.gpuFarSources.size() * 3);
  if (frame.pass == BgfxCameraPass3D::Color) {
    RuntimeProfiler::setGauge("Renderer3D.gpu_far.candidate_instances",
                              candidateInstances);
    RuntimeProfiler::setGauge("Renderer3D.gpu_far.sources_submitted",
                              visibility.gpuFarSources.size());
    RuntimeProfiler::setGauge("Renderer3D.gpu_far.dispatches",
                              gpuFarInstances_.statistics().dispatches);
    RuntimeProfiler::setGauge("Renderer3D.gpu_far.shadow_dispatches",
                              gpuFarInstances_.statistics().shadowDispatches);
    RuntimeProfiler::setGauge(
        "Renderer3D.shadow_triangle_count_gpu_owned",
        gpuFarInstances_.statistics().shadowDispatches > 0 ||
                foliageVolumes_.statistics().gpuShadowDispatches > 0
            ? 1
            : 0);
    RuntimeProfiler::setGauge("Renderer3D.gpu_far.triangle_count_gpu_owned",
                              candidateInstances > 0 ? 1 : 0);
    const bool canopyGpuOwned = std::any_of(
        visibility.foliageVolumes.begin(), visibility.foliageVolumes.end(),
        [](const auto &draw) { return draw.gpuInstances != nullptr; });
    RuntimeProfiler::setGauge("Renderer3D.triangle_count_gpu_owned",
                              candidateInstances > 0 || canopyGpuOwned ? 1 : 0);
  }
  return true;
}
} // namespace demi::runtime::render
