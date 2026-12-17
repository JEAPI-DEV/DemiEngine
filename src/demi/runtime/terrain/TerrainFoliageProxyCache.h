#pragma once

#include "demi/runtime/terrain/TerrainFoliageProxy.h"

#include <cstdint>
#include <unordered_map>

namespace demi::runtime {

// Immutable proxy geometry is keyed by tile identity and source revision. A
// camera may request the same far tile for the main view and shadow views
// without rebuilding its aggregate representation.
class TerrainFoliageProxyCache {
public:
  struct Entry {
    std::uint64_t revision = 0;
    TerrainFoliageProxyMesh mesh;
  };

  [[nodiscard]] const TerrainFoliageProxyMesh &get(
      std::uint64_t tileId, std::uint64_t revision,
      const TerrainFoliageHierarchy &hierarchy, const TerrainFoliageTile &tile,
      std::span<const std::uint32_t> prototypeColors = {});

  void clear() noexcept { entries_.clear(); }
  [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }

private:
  std::unordered_map<std::uint64_t, Entry> entries_;
};

} // namespace demi::runtime
