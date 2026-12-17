#include "demi/runtime/render/bgfx3d/TerrainFoliageGpuProxyCache.h"

namespace demi::runtime::render {

TerrainFoliageGpuProxy *TerrainFoliageGpuProxyCache::get(
    std::uint64_t tileId, std::uint64_t revision,
    const demi::runtime::TerrainFoliageProxyMesh &mesh, std::string &error) {
  auto &entry = entries_[tileId];
  if (!entry.proxy) {
    entry.proxy = std::make_unique<TerrainFoliageGpuProxy>(resources_);
  }
  if (entry.revision != revision || !entry.proxy->valid()) {
    entry.proxy->clear();
    if (!entry.proxy->upload(mesh, error)) {
      entries_.erase(tileId);
      return nullptr;
    }
    entry.revision = revision;
  }
  return entry.proxy.get();
}

void TerrainFoliageGpuProxyCache::clear() { entries_.clear(); }

} // namespace demi::runtime::render
