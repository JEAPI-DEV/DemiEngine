#pragma once
#include "demi/runtime/render/bgfx3d/FoliageVoxelVolume3D.h"
#include "demi/runtime/scene/Transform3DHierarchy.h"
#include <cstddef>
#include <span>
#include <stop_token>
#include <vector>

namespace demi::runtime::render {
struct FoliageTileNode3D {
  MeshBounds3D bounds;
  float geometricError = 0;
  std::size_t first = 0;
  std::size_t count = 0;
  std::size_t left = 0;
  std::size_t right = 0;
  bool leaf = true;
  std::shared_ptr<const FoliageVoxelVolume3D> volume;
};

// A source's stable ordered instance indices are partitioned once on a worker.
// A selected ancestor covers its complete membership and stops traversal.
struct FoliageTileHierarchy3D {
  std::vector<FoliageTileNode3D> nodes;
  std::vector<std::size_t> order;
  std::vector<WorldTransform3D> transforms;
  [[nodiscard]] std::size_t bytes() const;
};

[[nodiscard]] FoliageTileHierarchy3D
buildFoliageTiles3D(const FoliageVoxelVolume3D &prototype,
                    std::span<const WorldTransform3D> transforms, Vec3 meshSize,
                    std::stop_token stop = {});
} // namespace demi::runtime::render
