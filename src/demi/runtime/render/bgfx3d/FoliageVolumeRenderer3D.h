#pragma once
#include "demi/runtime/concurrency/JobSystem.h"
#include "demi/runtime/render/bgfx3d/BgfxCameraFrame3D.h"
#include "demi/runtime/render/bgfx3d/FoliageVolumeDraw3D.h"
#include "demi/runtime/render/bgfx3d/FoliageVoxelVolume3D.h"
#include "demi/runtime/render/bgfx3d/MeshInstanceBatch3D.h"
#include "demi/runtime/render/bgfx3d/MeshInstancePreparation3D.h"
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace demi::runtime::render {
struct FoliageVolumeStatistics3D {
  // Total tiles in ready hierarchies and how many currently own GPU bricks.
  std::size_t totalTiles = 0;
  std::size_t uploadedTiles = 0;
  std::size_t tileUploadsThisPresentation = 0;
  std::size_t tileEvictionsThisPresentation = 0;
  std::size_t selectionPreparationsThisPresentation = 0;
  std::size_t transformPreparationsThisPresentation = 0;
  std::size_t budgetMisses = 0;
  std::size_t tierPartitionsThisPresentation = 0;
  std::size_t copyTierTestsThisPresentation = 0;
  std::size_t nodeTierTestsThisPresentation = 0;
  std::size_t gpuBytes = 0;
  std::size_t gpuSourceRecords = 0;
  std::size_t gpuShadowDispatches = 0;
};

class SceneFrustum3D;

class FoliageVolumeRenderer3D {
public:
  using PrototypeResolver =
      std::function<std::shared_ptr<const FoliageVoxelVolume3D>(
          std::string_view)>;
  FoliageVolumeRenderer3D(GpuResources &resources, JobSystem &jobs);
  ~FoliageVolumeRenderer3D();
  // Preparation, uploads and retirement happen before any view in a camera's
  // presentation. Selection never publishes a replacement partway through it.
  [[nodiscard]] bool beginPresentation(
      const World &world,
      std::span<const MeshInstancePreparation3D::EntitySource> sources,
      const PrototypeResolver &prototypes, std::string &error);
  void clear();
  [[nodiscard]] FoliageVolumeStatistics3D statistics() const;
  // Selected aggregate and per-tree voxel tiles upload on first demand,
  // bounded per presentation. Unselected hierarchy levels keep no GPU brick.
  [[nodiscard]] bool select(const Entity &entity, const WorldTransform3D &owner,
                            const BgfxCameraFrame3D &frame,
                            const BgfxCameraFrame3D &lodCamera,
                            std::vector<std::size_t> &ordinaryCopies,
                            std::vector<FoliageVolumeDraw3D> &draws,
                            const SceneFrustum3D *frustum = nullptr);
  [[nodiscard]] bool
  submit(std::span<const FoliageVolumeDraw3D> draws, RenderCommands &commands,
         const BgfxCameraFrame3D &frame, SamplerHandle sampler,
         std::span<const DrawUniformValue> lighting, std::uint32_t &drawCount,
         std::uint32_t &triangles, std::string &error);

private:
  struct State;
  std::unique_ptr<State> state_;
  MeshInstanceBatch3D batches_;
  GpuMesh3D boundsMesh_;
  ProgramHandle voxelProgram_;
  ProgramHandle voxelInstancedProgram_;
  ProgramHandle voxelDepthProgram_;
  ProgramHandle voxelInstancedDepthProgram_;
  UniformHandle gridUniform_;
  UniformHandle rayUniform_;
  UniformHandle atlasUniform_;
};
} // namespace demi::runtime::render
