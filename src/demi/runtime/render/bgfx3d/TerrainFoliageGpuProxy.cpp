#include "demi/runtime/render/bgfx3d/TerrainFoliageGpuProxy.h"

#include <vector>

namespace demi::runtime::render {

bool TerrainFoliageGpuProxy::upload(
    const demi::runtime::TerrainFoliageProxyMesh &source, std::string &error) {
  std::vector<GpuMeshVertex3D> vertices;
  vertices.reserve(source.vertices.size());
  for (const auto &vertex : source.vertices) {
    vertices.push_back({vertex.position.x, vertex.position.y, vertex.position.z,
                        vertex.normal.x, vertex.normal.y, vertex.normal.z,
                        vertex.color, vertex.uv.x, vertex.uv.y});
  }
  return mesh_.uploadPrepared(vertices, source.indices, error);
}

bool TerrainFoliageGpuProxy::draw(
    RenderCommands &commands, std::uint16_t viewId, ProgramHandle program,
    TextureHandle texture, SamplerHandle sampler,
    const std::array<float, 16> &transform, const DrawState &state,
    std::string &error) const {
  return mesh_.draw(commands, viewId, program, texture, sampler, transform,
                    state, error);
}

} // namespace demi::runtime::render
