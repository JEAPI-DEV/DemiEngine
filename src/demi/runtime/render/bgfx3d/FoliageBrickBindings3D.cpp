#include "demi/runtime/render/bgfx3d/FoliageBrickBindings3D.h"
namespace demi::runtime::render {
FoliageBrickBindings3D::FoliageBrickBindings3D(RenderCommands &commands,
                                               UniformHandle grid,
                                               UniformHandle ray,
                                               UniformHandle atlas,
                                               const BgfxCameraFrame3D &frame)
    : commands_(commands), gridUniform_(grid), rayUniform_(ray),
      atlasUniform_(atlas),
      ray_{frame.forward.x, frame.forward.y, frame.forward.z,
           frame.camera.perspective ? 0.F : 1.F} {}
void FoliageBrickBindings3D::bind(const FoliageVoxelBrick3D &brick) {
  brick_ = &brick;
}
std::uint32_t
FoliageBrickBindings3D::availableInstances(std::uint16_t stride,
                                           std::uint32_t requested) const {
  return commands_.availableInstances(stride, requested);
}
bool FoliageBrickBindings3D::configureView2D(const View2DConfig &view,
                                             std::string &error) {
  return commands_.configureView2D(view, error);
}
bool FoliageBrickBindings3D::configureView3D(const View3DConfig &view,
                                             std::string &error) {
  return commands_.configureView3D(view, error);
}
bool FoliageBrickBindings3D::submit(const TransientDraw &draw,
                                    std::string &error) {
  return commands_.submit(draw, error);
}
template <class Draw>
bool FoliageBrickBindings3D::submitBrick(Draw draw, std::string &error) {
  if (!brick_ || draw.texture != brick_->texture) {
    error = "Foliage draw references an unbound voxel brick";
    return false;
  }
  uniforms_.assign(draw.uniforms.begin(), draw.uniforms.end());
  uniforms_.push_back({.handle = gridUniform_, .values = brick_->grid});
  uniforms_.push_back({.handle = rayUniform_, .values = ray_});
  uniforms_.push_back(
      {.handle = atlasUniform_, .values = brick_->atlasCoordinates});
  draw.uniforms = uniforms_;
  return commands_.submit(draw, error);
}
bool FoliageBrickBindings3D::submit(const BufferedDraw &draw,
                                    std::string &error) {
  return submitBrick(draw, error);
}
bool FoliageBrickBindings3D::submit(const InstancedBufferedDraw &draw,
                                    std::string &error) {
  return submitBrick(draw, error);
}
bool FoliageBrickBindings3D::submit(const GpuInstancedDraw &draw,
                                    std::string &error) {
  return submitBrick(draw, error);
}
} // namespace demi::runtime::render
