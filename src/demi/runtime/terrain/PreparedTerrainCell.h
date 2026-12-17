#pragma once

#include "demi/runtime/scene/RuntimePrefabService.h"
#include "demi/runtime/terrain/TerrainFoliageHierarchy.h"
#include <cstddef>
#include <map>
#include <vector>

namespace demi::runtime {
// Immutable scene data prepared without touching the live world.
// MeshInstances3D owns shared transform storage, so main-thread adoption does
// not reconstruct per-instance labels or transforms.
struct PreparedTerrainCell {
  std::vector<Entity> batches;
  std::map<std::string, PreparedPrefabInstance, std::less<>> prefabInstances;
  // Retained instance/geometry/string payload estimate; excludes shared assets,
  // ECS registry overhead, authoring metadata and allocator bookkeeping.
  // Charged with the cell's preparation reserve.
  std::size_t accountedBytes = 0;
  // Render-only spatial metadata is prepared beside the scene batch. The
  // renderer can consume this without rebuilding a hierarchy on the frame
  // thread when the GPU foliage path is enabled.
  std::shared_ptr<const TerrainFoliageHierarchy> foliageHierarchy;
};
} // namespace demi::runtime
