#pragma once

#include "demi/runtime/render/bgfx3d/BgfxCameraFrame3D.h"
#include "demi/runtime/render/bgfx3d/FoliageVolumeDraw3D.h"
#include "demi/runtime/render/bgfx3d/MeshBounds3D.h"
#include "demi/runtime/render/bgfx3d/MeshInstancePreparation3D.h"
#include "demi/runtime/scene/Transform3DHierarchy.h"
#include "demi/runtime/terrain/TerrainRenderLod.h"
#include <array>
#include <functional>
#include <string_view>

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

namespace demi::runtime {
class Entity;
class JobSystem;
struct World;
struct MeshRendererComponent;
struct MeshMaterialSections3D;
class TerrainLodResidency;
} // namespace demi::runtime

namespace demi::runtime::render {
class TerrainDrawSelection3D;
class TerrainCameraDemand3D;
class TerrainPatchBatch3D;
class GpuMesh3D;
class MaterialLibrary;
class MeshInstancePreparation3D;
using ModelBoundsResolver3D =
    std::function<std::optional<MeshBounds3D>(std::string_view)>;

struct VisibleMesh3D {
  const Entity *entity = nullptr;
  WorldTransform3D transform;
  std::optional<std::size_t> materialSection;
  // A depth-only pass may share the first section's state across the full mesh.
  bool drawAllSections = false;
  // Native terrain render variants replace geometry/sections only. Appearance
  // and gameplay collision remain on the original generated entity.
  std::shared_ptr<const MeshRendererComponent> terrainGeometry;
  std::shared_ptr<const PreparedTerrainLodLevel> terrainPreparedLevel;
  const MeshMaterialSections3D *terrainSections = nullptr;
  // Imported model appearance belongs to its resource, not the authored entity.
  const MeshMaterialSections3D *modelSections = nullptr;
  std::size_t terrainLevel = 0;
  bool terrainSurface = false;
  const GpuMesh3D *terrainGpuMesh = nullptr;
  // Transient renderer preparation, valid through the current presentation.
  // Null for ordinary entities and callers using uncached extraction.
  const std::array<float, 16> *preparedModelMatrix = nullptr;
  const MeshInstancePreparation3D::EntitySource *preparedSource = nullptr;
  bool foliageDetailed = false;
};

using ModelSectionsResolver3D =
    std::function<const MeshMaterialSections3D *(const VisibleMesh3D &, Vec3)>;
// Eligible instance sources resolve their LOD/material groups once during
// compiled submission, rather than expanding sections for every visible copy.
using CompiledInstanceSource3D = std::function<bool(const VisibleMesh3D &)>;
// Fully settled far copies belong to a persistent GPU stream. Returning no
// threshold keeps the existing CPU path, including pending replacements.
using GpuFarOwnership3D = std::function<std::optional<float>(const Entity &)>;

struct InstanceSourceGeometry3D {
  std::optional<MeshBounds3D> bounds;
  float windExpansion = 0;
};
[[nodiscard]] InstanceSourceGeometry3D instanceSourceGeometry3D(
    const Entity &, const ModelBoundsResolver3D &, const MaterialLibrary *);

class PreparedInstanceView3D;

struct GpuFarSourceSelection3D {
  const Entity *entity = nullptr;
  float minimumDistance = 0;
};

struct SceneVisibility3D {
  std::vector<VisibleMesh3D> meshes;
  std::size_t considered = 0;
  std::size_t culled = 0;
  std::size_t instanceNodesTested = 0;
  std::size_t shadowHullSourcesRejected = 0;
  std::size_t shadowHullCopiesRejectedByIndex = 0;
  std::size_t shadowHullCopiesRejected = 0;
  std::size_t instanceCopiesExamined = 0;
  std::size_t instanceCopiesRejectedByIndex = 0;
  std::size_t instanceSourcesReused = 0;
  std::size_t instanceCopiesReused = 0;
  std::size_t sectionSourcesExamined = 0;
  std::size_t sectionCopiesExamined = 0;
  std::size_t sectionDrawsEmitted = 0;
  // Sources visited by this extraction and, when a prepared shadow cache was
  // used, how many candidate sources came from that shared preparation.
  std::size_t scannedSources = 0;
  std::size_t shadowCandidateSources = 0;
  std::vector<FoliageVolumeDraw3D> foliageVolumes;
  std::vector<GpuFarSourceSelection3D> gpuFarSources;
  std::optional<Vec3> gpuFarLodPosition;
};

using FoliageCandidates3D = std::function<bool(const Entity &, const WorldTransform3D &,
    std::vector<std::size_t> &, std::vector<FoliageVolumeDraw3D> &)>;

// Presentation-local shadow caster preparation shared by every directional
// shadow cascade of one camera. View-independent source filters, bounds and
// instance copy preparation run once; each cascade still applies its own
// frustum, receiver hull and shadow LOD floor.
class ShadowCasterCache3D {
public:
  struct Statistics {
    std::size_t candidateSources = 0;
    std::size_t instancedSources = 0;
    std::size_t extractedViews = 0;
  };

  ShadowCasterCache3D();
  ~ShadowCasterCache3D();
  ShadowCasterCache3D(const ShadowCasterCache3D &) = delete;
  ShadowCasterCache3D &operator=(const ShadowCasterCache3D &) = delete;

  void reset();
  [[nodiscard]] const Statistics &statistics() const;

private:
  friend void prepareShadowCasters3D(
      ShadowCasterCache3D &, const World &, const BgfxCameraFrame3D &,
      MeshInstancePreparation3D &, JobSystem *, const MaterialLibrary *,
      const ModelBoundsResolver3D &);
  friend SceneVisibility3D extractVisibleMeshes3D(
      const World &, const BgfxCameraFrame3D &, JobSystem *,
      TerrainDrawSelection3D *, const BgfxCameraFrame3D *,
      TerrainLodResidency *, TerrainCameraDemand3D *,
      const TerrainPatchBatch3D *, const MaterialLibrary *,
      const ModelBoundsResolver3D &, MeshInstancePreparation3D *,
      PreparedInstanceView3D *, const ModelSectionsResolver3D &,
      const CompiledInstanceSource3D &, const FoliageCandidates3D &,
      ShadowCasterCache3D *, const GpuFarOwnership3D &);
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// Builds the shared shadow candidate set for one camera's cascades. The
// renderer calls this once after resolving its cascade depth frames.
void prepareShadowCasters3D(
    ShadowCasterCache3D &cache, const World &world,
    const BgfxCameraFrame3D &frame,
    MeshInstancePreparation3D &instancePreparation, JobSystem *jobs,
    const MaterialLibrary *materials,
    const ModelBoundsResolver3D &modelBounds);

// Extracts immutable draw inputs in World order. Bounds tests may run on the
// engine worker pool, while resource uploads and GPU commands remain on the
// render thread. A prepared shadow cache avoids rescanning the world and
// re-preparing view-independent instance metadata for each cascade.
[[nodiscard]] SceneVisibility3D
extractVisibleMeshes3D(const World &world, const BgfxCameraFrame3D &frame,
                       JobSystem *jobs = nullptr,
                       TerrainDrawSelection3D *terrainSelection = nullptr,
                       const BgfxCameraFrame3D *lodCamera = nullptr,
                       TerrainLodResidency *terrainResidency = nullptr,
                       TerrainCameraDemand3D *terrainDemand = nullptr,
                       const TerrainPatchBatch3D *terrainPatches = nullptr,
                       const MaterialLibrary *materials = nullptr,
                       const ModelBoundsResolver3D &modelBounds = {},
                       MeshInstancePreparation3D *instancePreparation = nullptr,
                       PreparedInstanceView3D *preparedInstances = nullptr,
                       const ModelSectionsResolver3D &modelSections = {},
                       const CompiledInstanceSource3D &compiledInstances = {},
                       const FoliageCandidates3D &foliageCandidates = {},
                       ShadowCasterCache3D *shadowCache = nullptr,
                       const GpuFarOwnership3D &gpuFarOwnership = {});

[[nodiscard]] bool terrainChunkVisible3D(const PreparedTerrainChunkLod &chunk,
                                         const WorldTransform3D &transform,
                                         const BgfxCameraFrame3D &frame);

// Bounds-only visibility for immutable meshes, including native water. Missing
// bounds remain conservatively visible; gameplay data is never consulted.
[[nodiscard]] bool meshBoundsVisible3D(const MeshRendererComponent &mesh,
                                       const WorldTransform3D &transform,
                                       const BgfxCameraFrame3D &frame);

// Bounds-only visibility for CPU preparation paths that already hold a
// MeshBounds3D and must not construct a full renderer component per instance.
[[nodiscard]] bool boundsVisible3D(const MeshBounds3D &bounds,
                                   const WorldTransform3D &transform,
                                   const BgfxCameraFrame3D &frame);

// Reusable frustum for culling many prepared bounds against one camera view.
class SceneFrustum3D {
public:
  explicit SceneFrustum3D(const BgfxCameraFrame3D &frame);
  ~SceneFrustum3D();
  SceneFrustum3D(const SceneFrustum3D &) = delete;
  SceneFrustum3D &operator=(const SceneFrustum3D &) = delete;

  [[nodiscard]] bool visible(const MeshBounds3D &bounds,
                              const WorldTransform3D &transform) const;
  [[nodiscard]] bool visibleSphere(const Vec3 center, float radius) const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace demi::runtime::render
