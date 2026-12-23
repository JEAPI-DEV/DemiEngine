#pragma once

#include "demi/runtime/render/backend/GpuResources.h"

#include <bgfx/bgfx.h>

namespace demi::runtime::render {

struct BgfxBufferReference {
  std::uint16_t index = UINT16_MAX;
  BufferKind kind = BufferKind::Vertex;
};

enum class BgfxGpuBufferKind {
  Vertex,
  DynamicVertex,
  Index32,
  DynamicIndex32,
  Indirect
};

struct BgfxGpuBufferReference {
  std::uint16_t index = UINT16_MAX;
  BgfxGpuBufferKind kind = BgfxGpuBufferKind::Vertex;
  GpuBufferUsage usage{};
  std::uint32_t byteSize = 0;
  std::uint32_t elementStride = 0;

  [[nodiscard]] explicit operator bool() const { return index != UINT16_MAX; }
};

// Private adapter shared only by bgfx implementation files. It keeps native
// handle resolution out of the public renderer and gameplay APIs.
class BgfxResourceLookup {
public:
  virtual ~BgfxResourceLookup() = default;

  [[nodiscard]] virtual bgfx::TextureHandle
  bgfxTexture(TextureHandle handle) const = 0;
  [[nodiscard]] virtual bgfx::UniformHandle
  bgfxSampler(SamplerHandle handle) const = 0;
  [[nodiscard]] virtual bgfx::UniformHandle
  bgfxUniform(UniformHandle handle) const = 0;
  [[nodiscard]] virtual bgfx::ProgramHandle
  bgfxProgram(ProgramHandle handle) const = 0;
  [[nodiscard]] virtual BgfxBufferReference
  bgfxBuffer(BufferHandle handle) const = 0;
  [[nodiscard]] virtual BgfxGpuBufferReference
  bgfxGpuBuffer(GpuBufferHandle) const {
    return {};
  }
  [[nodiscard]] virtual bool bgfxProgramIsCompute(ProgramHandle) const {
    return false;
  }
  [[nodiscard]] virtual bgfx::FrameBufferHandle
  bgfxFrameBuffer(FrameBufferHandle handle) const = 0;
};

} // namespace demi::runtime::render
