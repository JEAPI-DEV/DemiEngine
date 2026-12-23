#pragma once

#include "demi/runtime/render/backend/ResourceHandle.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace demi::runtime::render {

struct TextureTag;
struct SamplerTag;
struct BufferTag;
struct GpuBufferTag;
struct ProgramTag;
struct FrameBufferTag;
struct UniformTag;

using TextureHandle = ResourceHandle<TextureTag>;
using SamplerHandle = ResourceHandle<SamplerTag>;
using BufferHandle = ResourceHandle<BufferTag>;
using GpuBufferHandle = ResourceHandle<GpuBufferTag>;
using ProgramHandle = ResourceHandle<ProgramTag>;
using FrameBufferHandle = ResourceHandle<FrameBufferTag>;
using UniformHandle = ResourceHandle<UniformTag>;

enum class TextureFormat { R8, RGBA8, BGRA8, RGBA32F, R32F };
enum class TextureFilter { Linear, Nearest };
enum class TextureWrap { Clamp, Repeat, Mirror };
enum class BufferKind { Vertex, DynamicVertex, Index16, Index32 };
enum class BuiltinProgram {
  Textured2D,
  Fog2D,
  WaterSurface3D,
  VertexColor3D,
  Textured3D,
  Lit3D,
  Lit3DInstanced,
  Lit3DSkinned,
  Directional3D,
  Sky3D,
  FoliageVoxel3D,
  FoliageVoxel3DInstanced,
  Directional3DInstanced,
  Directional3DSkinned,
  PostProcess2D,
  LinearDepthResolve3D,
  Terrain3D,
  Terrain3DDirectional,
  TerrainMapped3D,
  TerrainMapped3DDirectional,
  TerrainMappedOpaque3D,
  TerrainMappedOpaque3DDirectional,
  Pbr3D,
  Pbr3DInstanced,
  Pbr3DSkinned,
  Pbr3DDirectional,
  Pbr3DDirectionalInstanced,
  Pbr3DDirectionalSkinned
};
enum class BuiltinComputeProgram {
  InstanceClear,
  InstanceCull,
  InstanceIndirect
};
enum class GpuBufferUsage : std::uint32_t {
  vertex = 1U << 0,
  index32 = 1U << 1,
  indirect = 1U << 2,
  computeRead = 1U << 3,
  computeWrite = 1U << 4,
  cpuUpdate = 1U << 5
};

[[nodiscard]] constexpr GpuBufferUsage
operator|(const GpuBufferUsage left, const GpuBufferUsage right) noexcept {
  return static_cast<GpuBufferUsage>(static_cast<std::uint32_t>(left) |
                                      static_cast<std::uint32_t>(right));
}
[[nodiscard]] constexpr GpuBufferUsage
operator&(const GpuBufferUsage left, const GpuBufferUsage right) noexcept {
  return static_cast<GpuBufferUsage>(static_cast<std::uint32_t>(left) &
                                      static_cast<std::uint32_t>(right));
}
constexpr GpuBufferUsage &operator|=(GpuBufferUsage &left,
                                     const GpuBufferUsage right) noexcept {
  left = left | right;
  return left;
}
[[nodiscard]] constexpr bool hasGpuBufferUsage(const GpuBufferUsage usage,
                                               const GpuBufferUsage flag) noexcept {
  return (usage & flag) == flag;
}
enum class UniformType { Vec4, Matrix3, Matrix4 };
enum class VertexSemantic {
  Position,
  Normal,
  Tangent,
  Bitangent,
  Color0,
  Color1,
  TexCoord0,
  TexCoord1,
  TexCoord2,
  TexCoord3,
  Indices,
  Weight
};
enum class VertexElementType { UInt8, Int16, Half, Float };

struct VertexAttribute {
  VertexSemantic semantic = VertexSemantic::Position;
  std::uint8_t components = 0;
  VertexElementType type = VertexElementType::Float;
  bool normalized = false;
  bool asInteger = false;
};

struct VertexLayout {
  std::vector<VertexAttribute> attributes;
};

struct TextureCreateInfo {
  std::uint16_t width = 1;
  std::uint16_t height = 1;
  TextureFormat format = TextureFormat::RGBA8;
  // Initial data makes the texture immutable. Allocate with empty data and
  // call updateTexture when the contents will change (atlases, light data).
  std::span<const std::byte> data;
  bool renderTarget = false;
  bool generateMipmaps = false;
  // RGB storage is sRGB; sampling decodes RGB before filtering. Alpha stays
  // linear. Data maps and display-space/UI textures leave this disabled.
  bool srgb = false;
  TextureFilter filter = TextureFilter::Linear;
  TextureWrap wrap = TextureWrap::Clamp;
  std::string debugName;
  int msaaSamples = 1;
  // Array data is layer-major; each layer contains its complete mip chain.
  std::uint16_t layers = 1;
  bool blitDestination = false;
  // CPU readback staging only: not a render target or sampled texture.
  bool readback = false;
  // Imported samplers may choose axes and filter stages independently.
  std::optional<TextureWrap> wrapV;
  std::optional<TextureFilter> minFilter;
  std::optional<TextureFilter> magFilter;
  std::optional<TextureFilter> mipFilter;
  // Preserve multisample storage for explicit shader resolution.
  bool sampleMultisample = false;
  // Preserve directional footprints for mapped surfaces viewed at grazing angles.
  bool anisotropic = false;
};

struct TextureUpdateInfo {
  std::uint16_t x = 0;
  std::uint16_t y = 0;
  std::uint16_t width = 0;
  std::uint16_t height = 0;
  std::span<const std::byte> data;
  std::uint16_t layer = 0;
  std::uint8_t mip = 0;
};

struct BufferCreateInfo {
  BufferKind kind = BufferKind::Vertex;
  std::span<const std::byte> data;
  VertexLayout vertexLayout;
  std::string debugName;
};

struct ProgramCreateInfo {
  std::span<const std::byte> vertexShader;
  std::span<const std::byte> fragmentShader;
  std::string debugName;
};

struct ComputeProgramCreateInfo {
  std::span<const std::byte> shader;
  std::string debugName;
};

// GPU buffers own storage that can be consumed by compute dispatches, draws,
// or indirect commands. Compute-write storage is GPU-authored only: it cannot
// be initialized or updated with CPU data. A combination of index32 and
// indirect describes the 32-bit draw-count buffer used by indirect-count
// submission.
struct GpuBufferCreateInfo {
  std::span<const std::byte> data;
  std::uint32_t byteSize = 0;
  std::uint32_t elementStride = 16;
  GpuBufferUsage usage = GpuBufferUsage::vertex;
  std::string debugName;
};

struct RenderTargetCreateInfo {
  std::uint16_t width = 1;
  std::uint16_t height = 1;
  TextureFormat colorFormat = TextureFormat::RGBA8;
  bool depth = true;
  std::string debugName;
  TextureFilter filter = TextureFilter::Linear;
  int msaaSamples = 1;
};

struct RenderTargetHandles {
  FrameBufferHandle frameBuffer;
  TextureHandle color;
  TextureHandle depth;
  // Mode submitted to the backend, which may lower it for device support.
  int msaaSamples = 1;
};

enum class TextureReadbackStatus { Pending, Ready, Cancelled };

// Destination storage is retained by the native context through completion or
// shutdown, even if the requesting resource owner or caller is destroyed.
// Read pixels only after Ready; pending storage must not be accessed/resized.
struct TextureReadback {
  std::uint16_t width = 0;
  std::uint16_t height = 0;
  std::uint32_t readyFrame = 0;
  std::uint64_t contextSerial = 0;
  TextureReadbackStatus status = TextureReadbackStatus::Pending;
  std::vector<std::byte> pixels;
};

struct BufferSlice {
  BufferHandle handle;
  std::uint32_t first = 0;
  std::uint32_t count = UINT32_MAX;
};

struct RenderDeviceLimits {
  std::uint32_t maxTextureSize = UINT16_MAX;
  std::uint32_t maxViews = UINT16_MAX;
  bool originBottomLeft = false;
  std::uint32_t maxTextureSamplers = 0;
  bool supportsInstancing = false;
  std::uint32_t maxTextureLayers = 1;
  bool supportsTextureBlit = false;
  bool supportsTextureReadback = false;
  std::uint32_t maxFrameBufferAttachments = 1;
  // The backend shader path can query the actual allocated MSAA sample count.
  bool supportsMultisampleCountQuery = false;
  bool supportsCompute = false;
  bool supportsDrawIndirect = false;
  bool supportsDrawIndirectCount = false;
  std::uint32_t maxComputeBindings = 0;
};

struct TextureCapabilities {
  bool sampled2D = false;
  bool vertexSampling = false;
  bool sampledArray = false;
  bool renderTarget = false;
  bool multisampleRenderTarget = false;
  bool sampledMultisample = false;
};

class GpuResources {
public:
  virtual ~GpuResources() = default;
  virtual RenderDeviceLimits limits() const { return {}; }
  virtual TextureCapabilities textureCapabilities(TextureFormat) const {
    return {};
  }
  GpuResources(const GpuResources &) = delete;
  GpuResources &operator=(const GpuResources &) = delete;

  [[nodiscard]] virtual TextureHandle
  createTexture(const TextureCreateInfo &info, std::string &error) = 0;
  [[nodiscard]] virtual bool
  updateTexture(TextureHandle, const TextureUpdateInfo &, std::string &error) {
    error = "This graphics resource backend cannot update textures.";
    return false;
  }
  [[nodiscard]] virtual std::shared_ptr<TextureReadback>
  readTexture(TextureHandle, std::string &error) {
    error = "This graphics resource backend cannot read textures.";
    return {};
  }
  [[nodiscard]] virtual SamplerHandle createSampler(std::string_view name,
                                                    std::string &error) = 0;
  [[nodiscard]] virtual UniformHandle createUniform(std::string_view name,
                                                    UniformType type,
                                                    std::uint16_t count,
                                                    std::string &error) = 0;
  [[nodiscard]] virtual BufferHandle createBuffer(const BufferCreateInfo &info,
                                                  std::string &error) = 0;
  [[nodiscard]] virtual bool
  updateBuffer(BufferHandle, std::span<const std::byte>, std::string &error) {
    error = "This graphics resource backend cannot update buffers.";
    return false;
  }
  [[nodiscard]] virtual GpuBufferHandle
  createGpuBuffer(const GpuBufferCreateInfo &, std::string &error) {
    error = "This graphics resource backend cannot create GPU buffers.";
    return {};
  }
  [[nodiscard]] virtual bool
  updateGpuBuffer(GpuBufferHandle, std::span<const std::byte>,
                   std::string &error) {
    error = "This graphics resource backend cannot update GPU buffers.";
    return false;
  }
  virtual bool destroyGpuBuffer(GpuBufferHandle) { return false; }
  [[nodiscard]] virtual std::size_t gpuBufferBytes() const { return 0; }
  [[nodiscard]] virtual ProgramHandle
  createProgram(const ProgramCreateInfo &info, std::string &error) = 0;
  [[nodiscard]] virtual ProgramHandle
  createComputeProgram(const ComputeProgramCreateInfo &, std::string &error) {
    error = "This graphics resource backend cannot create compute programs.";
    return {};
  }
  [[nodiscard]] virtual ProgramHandle
  createBuiltinComputeProgram(BuiltinComputeProgram, std::string &error) {
    error =
        "This graphics resource backend cannot create built-in compute programs.";
    return {};
  }
  [[nodiscard]] virtual ProgramHandle
  createBuiltinProgram(BuiltinProgram program, std::string &error) = 0;
  [[nodiscard]] virtual ProgramHandle
  createBuiltinProgram(BuiltinProgram program, bool linearDepthOutput,
                         std::string &error) {
    if (linearDepthOutput) {
      error = "This backend does not provide analytic-depth MRT shaders.";
      return {};
    }
    return createBuiltinProgram(program, error);
  }
  // Stable name used by cooked shader manifests (vulkan, opengl, opengles,
  // or noop). Keeping this query here prevents material code from depending
  // on bgfx renderer enums.
  [[nodiscard]] virtual std::string_view shaderBackend() const = 0;
  [[nodiscard]] virtual RenderTargetHandles
  createRenderTarget(const RenderTargetCreateInfo &info,
                     std::string &error) = 0;

  // Attach existing textures without transferring their ownership. This is
  // required when an opaque MRT and its continuation share color/hardware depth.
  [[nodiscard]] virtual FrameBufferHandle
  createFrameBuffer(std::span<const TextureHandle> attachments,
                      const std::string &debugName, std::string &error) {
    error = "This backend cannot attach existing render-target textures.";
    return {};
  }

  virtual bool destroy(TextureHandle handle) = 0;
  virtual bool destroy(SamplerHandle handle) = 0;
  virtual bool destroy(UniformHandle handle) = 0;
  virtual bool destroy(BufferHandle handle) = 0;
  virtual bool destroy(ProgramHandle handle) = 0;
  virtual bool destroy(FrameBufferHandle handle) = 0;
  virtual void clear() = 0;

protected:
  GpuResources() = default;
};

[[nodiscard]] std::unique_ptr<GpuResources> createBgfxGpuResources();

} // namespace demi::runtime::render
