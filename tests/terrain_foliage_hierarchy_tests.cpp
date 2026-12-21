#include "demi/runtime/terrain/TerrainFoliageHierarchy.h"
#include "demi/runtime/terrain/TerrainFoliageProxy.h"
#include "demi/runtime/terrain/TerrainFoliageProxyCache.h"

#include <cassert>
#include <iostream>
#include <chrono>
#include <string_view>
#include <vector>

using namespace demi::runtime;

int main(int argc, char **argv) {
  std::vector<TerrainFoliageInstance> instances;
  instances.reserve(4096);
  for (std::size_t index = 0; index < 4096; ++index) {
    instances.push_back({.position = {static_cast<float>(index % 128) * 8.0F,
                                      0.0F,
                                      static_cast<float>(index / 128) * 8.0F},
                          .radius = 2.0F,
                          .prototype = static_cast<std::uint32_t>(index % 4)});
  }

  TerrainFoliageHierarchy hierarchy({.leafSize = 16.0F,
                                      .maxInstancesPerLeaf = 32,
                                      .maxDepth = 10,
                                      .aggregateDistance = 160.0F});
  hierarchy.rebuild(instances);
  assert(hierarchy.instances().size() == instances.size());
  assert(hierarchy.tiles().size() > 1);
  const auto proxy = buildTerrainFoliageProxy(hierarchy, hierarchy.tiles().front());
  assert(proxy.vertices.size() <= 32);
  assert(proxy.indices.size() <= 48);
  TerrainFoliageProxyCache proxyCache;
  const auto &cachedProxy = proxyCache.get(7, 1, hierarchy,
                                           hierarchy.tiles().front());
  assert(&cachedProxy == &proxyCache.get(7, 1, hierarchy,
                                         hierarchy.tiles().front()));
  assert(proxyCache.size() == 1);
  const auto &updatedProxy =
      proxyCache.get(7, 2, hierarchy, hierarchy.tiles().front());
  assert(!updatedProxy.vertices.empty());

  const auto close = hierarchy.select({64.0F, 0.0F, 64.0F}, 200.0F);
  const auto far = hierarchy.select({300.0F, 0.0F, 300.0F}, 1000.0F);
  assert(!close.empty());
  assert(!far.empty());
  bool hasInstances = false;
  for (const auto &tile : close) {
    hasInstances |= tile.representation == TerrainFoliageRepresentation::IndividualInstances;
  }
  assert(hasInstances);
  bool hasFarAggregate = false;
  for (const auto &tile : far)
    hasFarAggregate |= tile.representation == TerrainFoliageRepresentation::AggregateTile;
  assert(hasFarAggregate);

  hierarchy.rebuild(std::span<const TerrainFoliageInstance>{});
  assert(hierarchy.tiles().empty());

  TerrainFoliageHierarchy virtualForest;
  virtualForest.rebuildProceduralGrid({-7500.0F, 0.0F, -7500.0F},
                                      {7500.0F, 120.0F, 7500.0F},
                                      10'000'000, 0, 4.0F, 512.0F);
  assert(virtualForest.instances().size() < 1'000);
  assert(!virtualForest.tiles().empty());
  assert(virtualForest.tiles().front().virtualInstanceCount == 10'000'000);
  const auto virtualProxy =
      buildTerrainFoliageProxy(virtualForest, virtualForest.tiles().front());
  assert(!virtualProxy.vertices.empty());
  assert(virtualProxy.indices.size() == 16U * 12U);
  const auto virtualSelection =
      virtualForest.select({0.0F, 20.0F, 0.0F}, 5'000.0F);
  assert(!virtualSelection.empty());
  bool hasVoxel = false;
  bool hasAggregate = false;
  for (const auto &tile : virtualSelection) {
    hasVoxel |= tile.representation == TerrainFoliageRepresentation::VoxelTile;
    hasAggregate |= tile.representation == TerrainFoliageRepresentation::AggregateTile;
  }
  assert(hasVoxel && hasAggregate);

  if (argc < 2 || std::string_view(argv[1]) != "--scale") {
    std::cout << "PASS: hierarchical foliage selection and empty rebuild\n";
    return 0;
  }

  std::vector<TerrainFoliageInstance> scaleProbe;
  scaleProbe.reserve(1'000'000);
  for (std::size_t index = 0; index < 1'000'000; ++index) {
    scaleProbe.push_back({.position = {static_cast<float>(index % 10'000),
                                       0.0F,
                                       static_cast<float>(index / 10'000)},
                          .radius = 1.0F,
                          .prototype = static_cast<std::uint32_t>(index % 8)});
  }
  const auto rebuildStart = std::chrono::steady_clock::now();
  hierarchy.rebuild(scaleProbe);
  const auto rebuildMs = std::chrono::duration<double, std::milli>(
                             std::chrono::steady_clock::now() - rebuildStart)
                             .count();
  const auto selectStart = std::chrono::steady_clock::now();
  const auto selected = hierarchy.select({5'000.0F, 0.0F, 50.0F}, 5'000.0F);
  const auto selectMs = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - selectStart)
                            .count();
  std::size_t selectedInstances = 0;
  for (const auto &item : selected) {
    const auto &tile = hierarchy.tiles()[item.tile];
    if (item.representation == TerrainFoliageRepresentation::IndividualInstances)
      selectedInstances += tile.instanceCount;
  }
  std::cout << "scale_probe instances=" << scaleProbe.size()
            << " tiles=" << hierarchy.tiles().size()
            << " selected_tiles=" << selected.size()
            << " selected_instances=" << selectedInstances
            << " rebuild_ms=" << rebuildMs << " select_ms=" << selectMs
            << '\n';
  std::cout << "PASS: hierarchical foliage selection and empty rebuild\n";
}
