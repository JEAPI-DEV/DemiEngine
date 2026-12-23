#include "demi/runtime/render/bgfx3d/FoliageTileHierarchy3D.h"
#include "demi/runtime/render/bgfx3d/MeshTransform3D.h"
#include <algorithm>
#include <numeric>

namespace demi::runtime::render {
namespace {
// Per-model prototype voxels keep 32 cells on the longest axis. Aggregate
// nodes are only selected when their projected error is already small; 16
// cells keep their per-tile payload eight times smaller (16 KiB vs 128 KiB).
constexpr unsigned AggregateResolution = 16;
// A far aggregate should replace a real patch of forest, not a handful of
// trees. Larger leaves also keep hierarchy tile count, build time and memory
// proportional to forest patches instead of individual placements.
constexpr std::size_t MaximumLeafInstances = 32;
constexpr float MaximumLeafFootprint = 96.0F;
} // namespace

std::size_t FoliageTileHierarchy3D::bytes() const {
  std::size_t bytes = nodes.size() * sizeof(FoliageTileNode3D) +
                      order.size() * sizeof(std::size_t) +
                      transforms.size() * sizeof(WorldTransform3D);
  for (const auto &node : nodes) {
    if (node.volume) {
      bytes += node.volume->cells.size() * sizeof(std::uint32_t);
    }
  }
  return bytes;
}

FoliageTileHierarchy3D
buildFoliageTiles3D(const FoliageVoxelVolume3D &prototype,
                    std::span<const WorldTransform3D> transforms, Vec3 meshSize,
                    std::stop_token stop) {
  FoliageTileHierarchy3D result;
  result.transforms.assign(transforms.begin(), transforms.end());
  result.order.resize(transforms.size());
  std::iota(result.order.begin(), result.order.end(), 0);
  struct BuiltNode {
    std::size_t index;
    std::shared_ptr<const FoliageVoxelVolume3D> volume;
  };
  const auto build = [&](auto &&self, std::size_t first,
                         std::size_t count) -> BuiltNode {
    if (stop.stop_requested() || count == 0) {
      return {};
    }
    const auto nodeIndex = result.nodes.size();
    result.nodes.push_back({.first = first, .count = count});
    std::vector<FoliageVoxelInstance3D> volumes;
    std::array<BuiltNode, 2> children;
    Vec3 placementMin = transforms[result.order[first]].position;
    Vec3 placementMax = placementMin;
    for (std::size_t offset = first; offset < first + count; ++offset) {
      const auto p = transforms[result.order[offset]].position;
      placementMin.x = std::min(placementMin.x, p.x);
      placementMin.z = std::min(placementMin.z, p.z);
      placementMax.x = std::max(placementMax.x, p.x);
      placementMax.z = std::max(placementMax.z, p.z);
    }
    const bool largeFootprint =
        std::max(placementMax.x - placementMin.x,
                 placementMax.z - placementMin.z) > MaximumLeafFootprint;
    if (count > 1 && (count > MaximumLeafInstances || largeFootprint)) {
      const bool splitX =
          placementMax.x - placementMin.x >= placementMax.z - placementMin.z;
      const auto middle = first + count / 2;
      std::nth_element(result.order.begin() + first,
                       result.order.begin() + middle,
                       result.order.begin() + first + count,
                       [&](std::size_t a, std::size_t b) {
                         const auto pa = transforms[a].position;
                         const auto pb = transforms[b].position;
                         const auto va = splitX ? pa.x : pa.z;
                         const auto vb = splitX ? pb.x : pb.z;
                         return va == vb ? a < b : va < vb;
                       });
      children[0] = self(self, first, count / 2);
      children[1] = self(self, middle, count - count / 2);
      constexpr std::array<float, 16> Identity{1, 0, 0, 0, 0, 1, 0, 0,
                                               0, 0, 1, 0, 0, 0, 0, 1};
      if (!children[0].volume || !children[1].volume) {
        return {};
      }
      volumes.push_back({children[0].volume.get(), Identity});
      volumes.push_back({children[1].volume.get(), Identity});
      result.nodes[nodeIndex].left = children[0].index;
      result.nodes[nodeIndex].right = children[1].index;
      result.nodes[nodeIndex].leaf = false;
    } else {
      for (std::size_t i = first; i < first + count; ++i) {
        volumes.push_back(
            {&prototype,
             composeMeshTransform3D(transforms[result.order[i]], meshSize)});
      }
    }
    auto volume = aggregateFoliageVoxels3D(volumes, AggregateResolution, stop);
    if (!volume) {
      return {};
    }
    auto &node = result.nodes[nodeIndex];
    node.bounds = volume->bounds;
    node.geometricError = volume->geometricError;
    // Single trees share the model brick; only multi-tree nodes need unique GPU
    // data.
    if (count > 1) {
      node.volume = volume;
    }
    return {nodeIndex, std::move(volume)};
  };
  const auto root = build(build, 0, transforms.size());
  if (!root.volume || stop.stop_requested()) {
    return {};
  }
  return result;
}
} // namespace demi::runtime::render
