#pragma once

#include "demi/runtime/scene/model/SceneTypes.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace demi::runtime {

// A compact spatial index for visual foliage. Gameplay entities and collidable
// vegetation remain owned by the scene world; this index owns only renderable
// placement metadata and can therefore scale independently of entity count.
struct TerrainFoliageInstance {
  Vec3 position{};
  float radius = 0.0F;
  std::uint32_t prototype = 0;
};

struct TerrainFoliageTile {
  Vec3 center{};
  float radius = 0.0F;
  std::size_t firstInstance = 0;
  std::size_t instanceCount = 0;
  // Internal nodes retain one source index per prototype. Leaves retain their
  // complete instance span for close-range rendering.
  std::size_t firstPrototype = 0;
  std::uint32_t prototypeCount = 0;
  std::uint32_t firstChild = 0;
  std::uint16_t childCount = 0;
  std::uint8_t depth = 0;
  std::uint64_t virtualInstanceCount = 0;
  bool procedural = false;

  [[nodiscard]] bool isLeaf() const noexcept { return childCount == 0; }
};

enum class TerrainFoliageRepresentation : std::uint8_t {
  Hidden,
  IndividualInstances,
  VoxelTile,
  AggregateTile,
};

struct TerrainFoliageVisibleTile {
  std::uint32_t tile = 0;
  TerrainFoliageRepresentation representation =
      TerrainFoliageRepresentation::Hidden;
};

class TerrainFoliageHierarchy {
public:
  struct Settings {
    float leafSize = 32.0F;
    std::size_t maxInstancesPerLeaf = 64;
    std::size_t maxDepth = 12;
    float aggregateDistance = 512.0F;
    float voxelDistance = 160.0F;
  };

  TerrainFoliageHierarchy();
  explicit TerrainFoliageHierarchy(Settings settings);

  void rebuild(std::span<const TerrainFoliageInstance> instances);

  // Builds a deterministic tile population without allocating one placement
  // record per tree. The count remains authored population data and is used by
  // aggregate rendering and residency decisions.
  void rebuildProceduralGrid(Vec3 minimum, Vec3 maximum,
                             std::uint64_t instanceCount,
                             std::uint32_t prototype = 0,
                             float instanceRadius = 1.0F,
                             float tileSize = 64.0F);

  // Selects tiles without walking individual instances outside leaves that are
  // close enough to require their source placement data. The returned order is
  // deterministic and independent of input order.
  [[nodiscard]] std::vector<TerrainFoliageVisibleTile>
  select(Vec3 camera, float viewDistance) const;

  [[nodiscard]] std::span<const TerrainFoliageInstance> instances() const
      noexcept {
    return instances_;
  }
  [[nodiscard]] std::span<const TerrainFoliageTile> tiles() const noexcept {
    return tiles_;
  }
  [[nodiscard]] std::span<const std::uint32_t>
  tileInstanceIndices(const TerrainFoliageTile &tile) const noexcept;
  [[nodiscard]] std::span<const std::uint32_t>
  tilePrototypeIndices(const TerrainFoliageTile &tile) const noexcept;

private:
  Settings settings_;
  std::vector<TerrainFoliageInstance> instances_;
  std::vector<TerrainFoliageTile> tiles_;
  std::vector<std::uint32_t> childLinks_;
  std::vector<std::uint32_t> instanceLinks_;
  std::vector<std::uint32_t> prototypeLinks_;
};

} // namespace demi::runtime
