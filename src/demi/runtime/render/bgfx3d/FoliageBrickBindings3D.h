#pragma once
#include "demi/runtime/render/bgfx3d/BgfxCameraFrame3D.h"
#include "demi/runtime/render/bgfx3d/FoliageVoxelBrick3D.h"
#include <map>
namespace demi::runtime::render {
// Adds brick-specific uniforms while the ordinary collector owns instancing,
// material grouping and the established lighting/shadow draw inputs.
class FoliageBrickBindings3D final : public RenderCommands {
public:
  FoliageBrickBindings3D(RenderCommands &commands, UniformHandle grid,
                         UniformHandle ray, UniformHandle atlas,
                         const BgfxCameraFrame3D &frame);
  void bind(const FoliageVoxelBrick3D &brick);
  std::uint32_t availableInstances(std::uint16_t stride,
                                   std::uint32_t requested) const override;
  bool configureView2D(const View2DConfig &view, std::string &error) override;
  bool configureView3D(const View3DConfig &view, std::string &error) override;
  bool submit(const TransientDraw &draw, std::string &error) override;
  bool submit(const BufferedDraw &draw, std::string &error) override;
  bool submit(const InstancedBufferedDraw &draw, std::string &error) override;
  bool submit(const GpuInstancedDraw &draw, std::string &error) override;
  bool dispatch(const ComputeDispatch &dispatch, std::string &error) override {
    return commands_.dispatch(dispatch, error);
  }

private:
  template <class Draw> bool submitBrick(Draw draw, std::string &error);
  RenderCommands &commands_;
  UniformHandle gridUniform_;
  UniformHandle rayUniform_;
  UniformHandle atlasUniform_;
  std::array<float, 4> ray_;
  const FoliageVoxelBrick3D *brick_ = nullptr;
  std::vector<DrawUniformValue> uniforms_;
};
} // namespace demi::runtime::render
