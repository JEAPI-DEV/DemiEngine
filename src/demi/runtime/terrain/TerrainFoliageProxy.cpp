#include "demi/runtime/terrain/TerrainFoliageProxy.h"

#include <algorithm>
#include <cmath>
#include <ranges>

namespace demi::runtime {
namespace {

void appendBillboard(TerrainFoliageProxyMesh &mesh, Vec3 position, float size,
                    std::uint32_t color) {
  const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
  const float half = std::max(size * 0.5F, 0.05F);
  mesh.vertices.push_back({{position.x - half, position.y, position.z}, {}, {0, 0}, color});
  mesh.vertices.push_back({{position.x + half, position.y, position.z}, {}, {1, 0}, color});
  mesh.vertices.push_back({{position.x + half, position.y + size, position.z}, {}, {1, 1}, color});
  mesh.vertices.push_back({{position.x - half, position.y + size, position.z}, {}, {0, 1}, color});
  mesh.indices.insert(mesh.indices.end(), {first, first + 1, first + 2,
                                           first, first + 2, first + 3});
}

} // namespace

TerrainFoliageProxyMesh buildTerrainFoliageProxy(
    const TerrainFoliageHierarchy &hierarchy, const TerrainFoliageTile &tile,
    std::span<const std::uint32_t> prototypeColors) {
  TerrainFoliageProxyMesh result;
  const auto members = hierarchy.tileInstanceIndices(tile);
  // A proxy has bounded geometry. One representative billboard per prototype
  // keeps distant cost independent of the number of source placements.
  std::vector<std::pair<std::uint32_t, TerrainFoliageInstance>> representatives;
  for (const auto member : members) {
    const auto &instance = hierarchy.instances()[member];
    const auto found = std::ranges::find_if(
        representatives, [&](const auto &entry) { return entry.first == instance.prototype; });
    if (found == representatives.end())
      representatives.push_back({instance.prototype, instance});
  }
  result.vertices.reserve(representatives.size() * 4);
  result.indices.reserve(representatives.size() * 6);
  for (const auto &[prototype, instance] : representatives) {
    const auto color = prototype < prototypeColors.size()
                           ? prototypeColors[prototype]
                           : 0xffffffffU;
    appendBillboard(result, instance.position,
                    std::max(tile.radius * 0.05F, instance.radius * 2.0F), color);
  }
  return result;
}

} // namespace demi::runtime
