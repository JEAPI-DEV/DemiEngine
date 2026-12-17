#pragma once

#include "demi/runtime/render/bgfx3d/GpuMesh3D.h"
#include "demi/runtime/terrain/TerrainFoliageProxy.h"

#include <array>
#include <cstdint>

namespace demi::runtime::render {

// GPU lifetime for one aggregate foliage tile. The CPU hierarchy owns source
// placement data; this object owns only the compact representation needed by a
// render view and can therefore be evicted independently of gameplay entities.
class TerrainFoliageGpuProxy {
public:
  explicit TerrainFoliageGpuProxy(GpuResources &resources) : mesh_(resources) {}

  [[nodiscard]] bool upload(const demi::runtime::TerrainFoliageProxyMesh &source,
                            std::string &error);
  [[nodiscard]] bool draw(RenderCommands &commands, std::uint16_t viewId,
                          ProgramHandle program, TextureHandle texture,
                          SamplerHandle sampler,
                          const std::array<float, 16> &transform,
                          const DrawState &state, std::string &error) const;
  void clear() { mesh_.clear(); }
  [[nodiscard]] bool valid() const { return mesh_.valid(); }
  [[nodiscard]] std::uint32_t indexCount() const { return mesh_.indexCount(); }

private:
  GpuMesh3D mesh_;
};

} // namespace demi::runtime::render
