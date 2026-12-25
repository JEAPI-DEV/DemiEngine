#pragma once

#include <bgfx/bgfx.h>
#include <cstdint>
#include <memory>

namespace demi::runtime::render {
struct BgfxPipelineStatistics {
  std::uint32_t preparations = 0;
  double totalMilliseconds = 0;
  double maximumMilliseconds = 0;
};

// CPU scope callbacks stay on their owning thread. Pipeline preparation
// timings are transferred from bgfx's render thread at the frame boundary.
std::unique_ptr<bgfx::CallbackI> makeBgfxProfileCallback();
BgfxPipelineStatistics takeBgfxPipelineStatistics(bgfx::CallbackI *callback);
} // namespace demi::runtime::render
