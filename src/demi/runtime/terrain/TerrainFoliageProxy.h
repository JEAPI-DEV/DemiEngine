#pragma once

#include "demi/runtime/terrain/TerrainFoliageHierarchy.h"

#include <cstdint>
#include <span>
#include <vector>

namespace demi::runtime {

struct TerrainFoliageProxyVertex {
  Vec3 position{};
  Vec3 normal{0.0F, 1.0F, 0.0F};
  Vec2 uv{};
  std::uint32_t color = 0xffffffffU;
};

struct TerrainFoliageProxyMesh {
  std::vector<TerrainFoliageProxyVertex> vertices;
  std::vector<std::uint32_t> indices;
};

// Builds a deliberately cheap aggregate representation for a tile. The proxy
// preserves the tile's silhouette and density impression while removing all
// per-instance transforms from distant rendering.
[[nodiscard]] TerrainFoliageProxyMesh buildTerrainFoliageProxy(
    const TerrainFoliageHierarchy &hierarchy,
    const TerrainFoliageTile &tile,
    std::span<const std::uint32_t> prototypeColors = {});

} // namespace demi::runtime
