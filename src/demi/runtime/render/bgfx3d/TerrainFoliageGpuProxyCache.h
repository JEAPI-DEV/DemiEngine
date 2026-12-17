#pragma once

#include "demi/runtime/render/bgfx3d/TerrainFoliageGpuProxy.h"

#include <cstdint>
#include <unordered_map>

namespace demi::runtime::render {

class TerrainFoliageGpuProxyCache {
public:
  explicit TerrainFoliageGpuProxyCache(GpuResources &resources)
      : resources_(resources) {}

  [[nodiscard]] TerrainFoliageGpuProxy *get(
      std::uint64_t tileId, std::uint64_t revision,
      const demi::runtime::TerrainFoliageProxyMesh &mesh, std::string &error);
  void clear();
  [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }

private:
  struct Entry {
    std::uint64_t revision = 0;
    std::unique_ptr<TerrainFoliageGpuProxy> proxy;
  };
  GpuResources &resources_;
  std::unordered_map<std::uint64_t, Entry> entries_;
};

} // namespace demi::runtime::render
