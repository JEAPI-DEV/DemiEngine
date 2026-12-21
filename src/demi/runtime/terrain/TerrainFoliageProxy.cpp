#include "demi/runtime/terrain/TerrainFoliageProxy.h"

#include <algorithm>
#include <cmath>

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

void appendCrossedBillboards(TerrainFoliageProxyMesh &mesh, Vec3 position,
                             float size, std::uint32_t color) {
  appendBillboard(mesh, position, size, color);
  const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
  const float half = std::max(size * 0.5F, 0.05F);
  mesh.vertices.push_back({{position.x, position.y, position.z - half}, {}, {0, 0}, color});
  mesh.vertices.push_back({{position.x, position.y, position.z + half}, {}, {1, 0}, color});
  mesh.vertices.push_back({{position.x, position.y + size, position.z + half}, {}, {1, 1}, color});
  mesh.vertices.push_back({{position.x, position.y + size, position.z - half}, {}, {0, 1}, color});
  mesh.indices.insert(mesh.indices.end(), {first, first + 1, first + 2,
                                           first, first + 2, first + 3});
}

} // namespace

TerrainFoliageProxyMesh buildTerrainFoliageProxy(
    const TerrainFoliageHierarchy &hierarchy, const TerrainFoliageTile &tile,
    std::span<const std::uint32_t> prototypeColors) {
  TerrainFoliageProxyMesh result;
  const auto members = hierarchy.tilePrototypeIndices(tile);
  // A proxy has bounded geometry. One representative billboard per prototype
  // keeps distant cost independent of the number of source placements.
  std::vector<std::pair<std::uint32_t, TerrainFoliageInstance>> representatives;
  for (const auto member : members) {
    const auto &instance = hierarchy.instances()[member];
    representatives.push_back({instance.prototype, instance});
  }
  result.vertices.reserve(representatives.size() * 4);
  result.indices.reserve(representatives.size() * 6);
  for (const auto &[prototype, instance] : representatives) {
    const auto color = prototype < prototypeColors.size()
                           ? prototypeColors[prototype]
                           : 0xff4f8f42U;
    const auto count = std::max<std::uint64_t>(tile.virtualInstanceCount, 1);
    const auto samples = std::min<std::uint64_t>(tile.procedural ? 16 : 1, count);
    for (std::uint64_t sample = 0; sample < samples; ++sample) {
      const float phase = static_cast<float>(sample) * 2.39996323F;
      const float fraction = (static_cast<float>(sample) + 0.5F) /
                             static_cast<float>(samples);
      const Vec3 position{
          tile.center.x + std::cos(phase) * tile.radius * 0.65F * fraction,
          instance.position.y,
          tile.center.z + std::sin(phase) * tile.radius * 0.65F * fraction};
      appendCrossedBillboards(
          result, position,
          std::max(tile.radius * (0.035F + 0.012F * fraction),
                   instance.radius * 2.0F),
          color);
    }
  }
  return result;
}

} // namespace demi::runtime
