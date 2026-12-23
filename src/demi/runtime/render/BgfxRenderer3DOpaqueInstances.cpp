#include "demi/runtime/render/BgfxRenderer3D.h"

#include "demi/runtime/render/bgfx3d/MeshTransform3D.h"
#include "demi/runtime/scene/components/3dcomponents/MeshRendererComponent.h"
#include "demi/runtime/scene/model/Entity.h"
#include "demi/runtime/scene/model/MeshMaterialSections3D.h"

#include <cmath>
#include <map>
#include <utility>

namespace demi::runtime::render {

bool BgfxRenderer3D::opaqueInstanceSourceEligible(
    const MeshInstancePreparation3D::EntitySource &source) const {
  if (!source.instances || !source.mesh || source.terrain || source.animation ||
      source.fade || source.relief || source.dentable ||
      !source.dents.empty()) {
    return false;
  }
  const auto &mesh = *source.mesh;
  if (!mesh.vertices.empty() || mesh.wireframe) {
    return false;
  }
  const auto supports = [&](const MaterialBinding *material) {
    if (material && material->program) {
      return false;
    }
    const auto surface = resolveMeshSurface3D(mesh, material);
    return !surface.transparent() && surface.state.writeDepth &&
           surface.state.topology == PrimitiveTopology::Triangles;
  };
  if (!mesh.material.empty()) {
    const auto *material = materials_.find(mesh.material);
    return material != nullptr && supports(material);
  }
  // Keep a source entirely on the ordinary path if any possible LOD requires
  // different semantics. No copy is partially owned by the compiled plan.
  for (const auto *model :
       {&mesh.model, &mesh.mediumLodModel, &mesh.lowLodModel}) {
    if (model->empty()) {
      continue;
    }
    const auto found = modelMeshes_.find(*model);
    if (found == modelMeshes_.end()) {
      return false;
    }
    const auto &sections = found->second->materialSections;
    if (sections) {
      for (const auto &section : sections->sections) {
        const auto *material = materials_.find(section.material);
        if (!material || !supports(material)) {
          return false;
        }
      }
    }
  }
  return supports(nullptr);
}

bool BgfxRenderer3D::compileOpaqueInstanceSource(
    const MeshInstancePreparation3D::EntitySource &source,
    const SceneVisibility3D &copies, const BgfxCameraFrame3D &frame,
    OpaqueInstancePlan3D &plan, std::string &error) {
  const auto &mesh = *source.mesh;
  // Tokens belong to the existing range-aware collector. Each selected LOD's
  // surface inputs are resolved once, then every copy appends only its matrix.
  // The dither value is part of the group key during a LOD crossfade.
  using GroupKey = std::pair<const std::string *, float>;
  std::map<GroupKey, std::vector<std::size_t>> lodGroups;
  const auto quantize = [](const float value) {
    return std::round(value * 4.0F) / 4.0F;
  };
  const auto appendCopy = [&](const std::string &model, const float dither,
                                const std::array<float, 16> &matrix) -> bool {
    const GroupKey key{&model, dither};
    if (const auto existing = lodGroups.find(key);
        existing != lodGroups.end()) {
      for (const auto token : existing->second) {
        plan.groups().appendTransform(token, matrix);
      }
      return true;
    }
    const GpuMesh3D *geometry = nullptr;
    const MeshMaterialSections3D *sections = nullptr;
    if (model.empty()) {
      geometry = primitiveMesh(mesh.shape, error);
    } else {
      const auto found = modelMeshes_.find(model);
      if (found == modelMeshes_.end()) {
        error = "Missing model geometry: " + model;
        return false;
      }
      geometry = &found->second->gpu;
      if (mesh.material.empty()) {
        sections = found->second->materialSections.get();
      }
    }
    if (!geometry) {
      return false;
    }
    std::vector<std::size_t> tokens;
    const auto add = [&](const std::string &materialId, std::uint32_t first,
                         std::uint32_t count) {
      const auto *material = materials_.find(materialId);
      const auto lighting = modelUnlit_.find(model);
      const bool unlit = (lighting != modelUnlit_.end() && lighting->second) ||
                         (material && material->unlit);
      MeshDrawSurface3D surface(mesh, material, {}, unlit, dither);
      const auto &textureId = mesh.texture.empty() && material
                                  ? material->albedoTexture
                                  : mesh.texture;
      const auto texture = materialTexture(textureId, ImageMipSemantic::Color);
      if (!textureId.empty() && !texture.handle) {
        error = "Missing material colour texture: " + textureId;
        return false;
      }
      surface.metalRough[3] =
          texture.handle && !texture.srgbDecoded ? 1.F : 0.F;
      const auto token = plan.groups().addSurface(
          *geometry, texture.handle ? texture.handle : whiteTexture_, mesh,
          material, surface, usesMeshPbrSurface3D(material, mesh), matrix,
          first, count);
      tokens.push_back(token);
      return true;
    };
    if (sections && !sections->sections.empty()) {
      for (const auto &section : sections->sections) {
        if (!add(section.material, section.firstIndex, section.indexCount)) {
          return false;
        }
      }
    } else if (!add(mesh.material, 0, UINT32_MAX)) {
      return false;
    }
    lodGroups.emplace(key, std::move(tokens));
    return true;
  };

  for (const auto &copy : copies.meshes) {
    const auto lod =
        selectModelLod(mesh, nullptr, copy.transform.position,
                       frame.lodPosition.value_or(frame.position),
                       copy.foliageDetailed,
                       staticShadowModelLodFloor3D(
                           copy, frame, frame.pass == BgfxCameraPass3D::Shadow));
    if (lod.isCulled) {
      ++plan.statistics().distanceCulled;
      continue;
    }
    ++plan.statistics().visibleCopies;
    plan.statistics().mediumLodMeshes += lod.level == 1 ? 1U : 0U;
    plan.statistics().lowLodMeshes += lod.level == 2 ? 1U : 0U;
    std::array<float, 16> localMatrix;
    const auto *matrix = copy.preparedModelMatrix;
    if (matrix == nullptr) {
      localMatrix = composeMeshTransform3D(copy.transform, mesh.size);
      matrix = &localMatrix;
    }
    const bool crossfade = frame.pass != BgfxCameraPass3D::Shadow &&
                            lod.blendModel != nullptr &&
                            !lod.blendModel->empty();
    if (!crossfade) {
      if (!appendCopy(*lod.model, 0.0F, *matrix)) {
        return false;
      }
      continue;
    }
    const float blend = quantize(lod.blend);
    if (blend < 1.0F && !appendCopy(*lod.blendModel, 1.0F - blend, *matrix)) {
      return false;
    }
    if (blend > 0.0F && !appendCopy(*lod.model, -blend, *matrix)) {
      return false;
    }
  }
  return true;
}

} // namespace demi::runtime::render
