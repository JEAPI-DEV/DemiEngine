#include "demi/runtime/render/bgfx3d/GpuInstanceCompaction3D.h"
#include "demi/runtime/camera/Camera3DMath.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace demi::runtime::render {
GpuInstanceStream3D::~GpuInstanceStream3D() {
  for (const auto handle :
       {source_, visible_, counter_, indirect_, selection_}) {
    if (handle) {
      resources_.destroyGpuBuffer(handle);
    }
  }
}
bool GpuInstanceStream3D::setSelection(std::span<const std::uint32_t> words,
                                       std::string &error) {
  // Pad to the backend's 16-byte vertex element. Tail bits are ignored by
  // the source-count guard in the kernel.
  const std::size_t wordCount = ((std::size_t(count_) + 127) / 128) * 4;
  if (!source_ || words.size() != wordCount) {
    error = "GPU instance selection does not match the source population";
    return false;
  }
  if (selection_ &&
      std::equal(words.begin(), words.end(), selectionWords_.begin())) {
    return true;
  }
  // A camera may prepare another presentation before bgfx executes earlier
  // views. Publish a new immutable mask instead of overwriting queued input.
  const auto next = resources_.createGpuBuffer(
      {.data = std::as_bytes(words),
       .byteSize = static_cast<std::uint32_t>(words.size_bytes()),
       .elementStride = 16,
       .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead,
       .debugName = "Instance tier ownership"},
      error);
  if (!next) {
    return false;
  }
  if (selection_) {
    resources_.destroyGpuBuffer(selection_);
  }
  selection_ = next;
  selectionWords_.assign(words.begin(), words.end());
  return true;
}
bool GpuInstanceStream3D::initialize(
    std::span<const GpuInstanceRecord3D> records, std::string &error) {
  const auto count = records.size();
  if (source_ || count == 0 ||
      count > UINT32_MAX / sizeof(GpuInstanceRecord3D) ||
      std::size_t(float(count)) != count) {
    error = "Invalid GPU instance source count or repeated initialization";
    return false;
  }
  count_ = static_cast<std::uint32_t>(count);
  source_ = resources_.createGpuBuffer(
      {.data = std::as_bytes(records),
       .byteSize = std::uint32_t(records.size_bytes()),
       .elementStride = 80,
       .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead,
       .debugName = "Persistent instance source"},
      error);
  visible_ = resources_.createGpuBuffer(
      {.byteSize = count_ * 64,
       .elementStride = 64,
       .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeWrite,
       .debugName = "Compacted instance stream"},
      error);
  counter_ = resources_.createGpuBuffer(
      {.byteSize = 16,
       .elementStride = 16,
       .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead |
                GpuBufferUsage::computeWrite,
       .debugName = "Compacted instance count"},
      error);
  indirect_ = resources_.createGpuBuffer(
      {.byteSize = 32,
       .elementStride = 16,
       .usage = GpuBufferUsage::indirect | GpuBufferUsage::computeWrite,
       .debugName = "Compacted instance draw"},
      error);
  return source_ && visible_ && counter_ && indirect_;
}
GpuInstanceView GpuInstanceStream3D::instances() const {
  return {.buffer = visible_, .count = count_, .stride = 64};
}
IndirectDrawView GpuInstanceStream3D::indirect() const {
  return {.commands = indirect_};
}
std::size_t GpuInstanceStream3D::bytes() const {
  return std::size_t(count_) * 144 + 48 + selectionWords_.size() * 4;
}
GpuInstanceCompaction3D::~GpuInstanceCompaction3D() { clear(); }
bool GpuInstanceCompaction3D::supported() const {
  const auto caps = resources_.limits();
  return caps.supportsCompute && caps.supportsDrawIndirect &&
         caps.supportsInstancing && caps.maxComputeBindings >= 4;
}
bool GpuInstanceCompaction3D::initialize(std::string &error) {
  if (cullProgram_) {
    return true;
  }
  if (!supported()) {
    error = "GPU instance compaction requires compute and indirect instancing";
    return false;
  }
  clearProgram_ = resources_.createBuiltinComputeProgram(
      BuiltinComputeProgram::InstanceClear, error);
  cullProgram_ = resources_.createBuiltinComputeProgram(
      BuiltinComputeProgram::InstanceCull, error);
  indirectProgram_ = resources_.createBuiltinComputeProgram(
      BuiltinComputeProgram::InstanceIndirect, error);
  parameters_ =
      resources_.createUniform("u_cullParams", UniformType::Vec4, 1, error);
  planes_ =
      resources_.createUniform("u_cullPlanes", UniformType::Vec4, 6, error);
  camera_ =
      resources_.createUniform("u_cullCamera", UniformType::Vec4, 1, error);
  lodPosition_ = resources_.createUniform("u_cullLodPosition",
                                          UniformType::Vec4, 1, error);
  view_ = resources_.createUniform("u_cullView", UniformType::Vec4, 4, error);
  geometry_ =
      resources_.createUniform("u_drawParams", UniformType::Vec4, 1, error);
  hullOrigin_ =
      resources_.createUniform("u_cullHullOrigin", UniformType::Vec4, 1, error);
  hullPlanes_ =
      resources_.createUniform("u_cullHullPlanes", UniformType::Vec4, 8, error);
  if (!clearProgram_ || !cullProgram_ || !indirectProgram_ || !parameters_ ||
      !planes_ || !camera_ || !lodPosition_ || !view_ || !geometry_ ||
      !hullOrigin_ || !hullPlanes_) {
    clear();
    return false;
  }
  return true;
}
void GpuInstanceCompaction3D::clear() {
  for (auto *handle : {&clearProgram_, &cullProgram_, &indirectProgram_}) {
    if (*handle) {
      resources_.destroy(*handle);
      *handle = {};
    }
  }
  for (auto *handle : {&parameters_, &planes_, &camera_, &lodPosition_, &view_,
                       &geometry_, &hullOrigin_, &hullPlanes_}) {
    if (*handle) {
      resources_.destroy(*handle);
      *handle = {};
    }
  }
}
bool GpuInstanceCompaction3D::dispatch(
    RenderCommands &commands, GpuInstanceStream3D &stream,
    const BgfxCameraFrame3D &frame, Vec3 lodPosition, float minimumDistance,
    float maximumDistance, std::uint32_t indexCount, std::uint32_t firstIndex,
    std::string &error) {
  if (!initialize(error)) {
    return false;
  }
  const auto projection = cameraProjection3D(
      frame.camera, frame.position, frame.forward, frame.up,
      {float(std::max(frame.viewportWidth, std::uint16_t{1})),
       float(std::max(frame.viewportHeight, std::uint16_t{1}))});
  if (!projection) {
    error = "GPU instance culling requires a valid projection";
    return false;
  }
  const float halfHeight = projection->halfHeight;
  const float halfWidth =
      halfHeight * projection->viewport.x / projection->viewport.y;
  const auto &forward = projection->forward;
  const auto &right = projection->right;
  const auto &up = projection->up;
  const std::array<float, 16> view{
      forward.x,
      forward.y,
      forward.z,
      projection->nearClip,
      right.x,
      right.y,
      right.z,
      halfWidth,
      up.x,
      up.y,
      up.z,
      halfHeight,
      projection->farClip,
      projection->perspective ? 1.F : 0.F,
      projection->perspective ? std::sqrt(1 + halfWidth * halfWidth) : 1.F,
      projection->perspective ? std::sqrt(1 + halfHeight * halfHeight) : 1.F};
  const std::array<float, 4> camera{frame.position.x, frame.position.y,
                                    frame.position.z, 1};
  const std::array<float, 4> lod{lodPosition.x, lodPosition.y, lodPosition.z,
                                 stream.selection_ ? 1.F : 0.F};
  const std::array<float, 4> parameters{
      float(stream.count_), minimumDistance * minimumDistance,
      maximumDistance > 0 ? maximumDistance * maximumDistance : 0.F, 1};
  const std::array<float, 24> noPlanes{};
  const auto &hull = frame.shadowCasterHull;
  const std::array<float, 4> hullOrigin{hull.origin[0], hull.origin[1],
                                        hull.origin[2], float(hull.count)};
  const auto hullPlanes = std::span<const float>(hull.planes.front().data(),
                                                 hull.planes.size() * 4);
  const std::array<DrawUniformValue, 7> uniforms{
      {{.handle = parameters_, .values = parameters},
       {.handle = planes_, .values = noPlanes, .count = 6},
       {.handle = camera_, .values = camera},
       {.handle = lodPosition_, .values = lod},
       {.handle = view_, .values = view, .count = 4},
       {.handle = hullOrigin_, .values = hullOrigin},
       {.handle = hullPlanes_, .values = hullPlanes, .count = 8}}};
  const std::array<ComputeBufferBinding, 1> clearBuffers{
      {{.stage = 0,
        .buffer = stream.counter_,
        .access = ComputeAccess::Write}}};
  if (!commands.dispatch({.viewId = frame.viewId,
                          .program = clearProgram_,
                          .buffers = clearBuffers},
                         error)) {
    return false;
  }
  std::array<ComputeBufferBinding, 4> cullBuffers{
      {{.stage = 0, .buffer = stream.source_, .access = ComputeAccess::Read},
       {.stage = 1,
        .buffer = stream.selection_ ? stream.selection_ : stream.source_,
        .access = ComputeAccess::Read},
       {.stage = 2, .buffer = stream.visible_, .access = ComputeAccess::Write},
       {.stage = 3,
        .buffer = stream.counter_,
        .access = ComputeAccess::ReadWrite}}};
  if (!commands.dispatch({.viewId = frame.viewId,
                          .program = cullProgram_,
                          .groupCountX = (stream.count_ + 63) / 64,
                          .uniforms = uniforms,
                          .buffers = cullBuffers},
                         error)) {
    return false;
  }
  const std::array<float, 4> geometry{float(indexCount), float(firstIndex), 0,
                                      0};
  const std::array<DrawUniformValue, 1> geometryUniform{
      DrawUniformValue{.handle = geometry_, .values = geometry}};
  const std::array<ComputeBufferBinding, 2> finalizeBuffers{
      {{.stage = 0, .buffer = stream.counter_, .access = ComputeAccess::Read},
       {.stage = 1,
        .buffer = stream.indirect_,
        .access = ComputeAccess::Write}}};
  return commands.dispatch({.viewId = frame.viewId,
                            .program = indirectProgram_,
                            .uniforms = geometryUniform,
                            .buffers = finalizeBuffers},
                           error);
}
} // namespace demi::runtime::render
