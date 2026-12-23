#pragma once
#include "demi/runtime/render/backend/RenderCommands.h"
#include "demi/runtime/render/bgfx3d/BgfxCameraFrame3D.h"
#include <array>
#include <span>

namespace demi::runtime::render {
struct GpuInstanceRecord3D {
  std::array<float, 16> transform;
  std::array<float, 4> bounds;
};
static_assert(sizeof(GpuInstanceRecord3D) == 80);

// Owns immutable source records and a bounded, reusable compacted stream.
// Output capacity is one record per source, independent of material/LOD count.
class GpuInstanceStream3D {
public:
  explicit GpuInstanceStream3D(GpuResources &resources)
      : resources_(resources) {}
  ~GpuInstanceStream3D();
  [[nodiscard]] bool initialize(std::span<const GpuInstanceRecord3D>,
                                std::string &error);
  [[nodiscard]] GpuInstanceView instances() const;
  [[nodiscard]] IndirectDrawView indirect() const;
  [[nodiscard]] std::uint32_t count() const { return count_; }
  [[nodiscard]] std::size_t bytes() const;

private:
  friend class GpuInstanceCompaction3D;
  GpuResources &resources_;
  GpuBufferHandle source_;
  GpuBufferHandle visible_;
  GpuBufferHandle counter_;
  GpuBufferHandle indirect_;
  std::uint32_t count_ = 0;
};

// Clear -> parallel classify/compact -> finalize. Workgroup-local allocation
// reduces global contention; no workgroup loops over the whole population.
class GpuInstanceCompaction3D {
public:
  explicit GpuInstanceCompaction3D(GpuResources &resources)
      : resources_(resources) {}
  ~GpuInstanceCompaction3D();
  [[nodiscard]] bool supported() const;
  [[nodiscard]] bool initialize(std::string &error);
  void clear();
  [[nodiscard]] bool dispatch(RenderCommands &, GpuInstanceStream3D &,
                              const BgfxCameraFrame3D &, Vec3 lodPosition,
                              float minimumDistance, float maximumDistance,
                              std::uint32_t indexCount,
                              std::uint32_t firstIndex, std::string &error);

private:
  GpuResources &resources_;
  ProgramHandle clearProgram_;
  ProgramHandle cullProgram_;
  ProgramHandle indirectProgram_;
  UniformHandle parameters_;
  UniformHandle planes_;
  UniformHandle camera_;
  UniformHandle lodPosition_;
  UniformHandle view_;
  UniformHandle geometry_;
};
} // namespace demi::runtime::render
