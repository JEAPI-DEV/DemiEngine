#include "demi/runtime/terrain/TerrainFoliageProxyCache.h"

namespace demi::runtime {

const TerrainFoliageProxyMesh &TerrainFoliageProxyCache::get(
    std::uint64_t tileId, std::uint64_t revision,
    const TerrainFoliageHierarchy &hierarchy, const TerrainFoliageTile &tile,
    std::span<const std::uint32_t> prototypeColors) {
  auto &entry = entries_[tileId];
  if (entry.revision != revision || entry.mesh.vertices.empty()) {
    entry.mesh = buildTerrainFoliageProxy(hierarchy, tile, prototypeColors);
    entry.revision = revision;
  }
  return entry.mesh;
}

} // namespace demi::runtime
