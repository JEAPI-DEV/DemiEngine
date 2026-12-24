#pragma once
#include "demi/runtime/concurrency/JobSystem.h"
#include "demi/runtime/render/bgfx3d/GpuInstanceCompaction3D.h"
#include "demi/runtime/render/bgfx3d/MeshBounds3D.h"
#include "demi/runtime/scene/components/3dcomponents/MeshInstances3DComponent.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace demi::runtime::render {
struct GpuFarInstanceSource3D {
  std::string_view id;
  const MeshInstances3DComponent *instances = nullptr;
  WorldTransform3D owner;
  Vec3 meshSize;
  MeshBounds3D bounds;
  float windExpansion = 0;
  float farBegin = 0;
};

// Persistent source lifetime follows stable IDs, registry/content revisions and
// geometry/owner changes. Pending or unsupported sources remain CPU-owned.
class GpuFarInstanceSources3D {
public:
  struct Statistics {
    std::size_t readySources = 0;
    std::size_t pendingSources = 0;
    std::size_t sourceRecords = 0;
    std::size_t uploadedRecords = 0;
    std::size_t allocatedBytes = 0;
    std::size_t dispatches = 0;
    std::size_t shadowDispatches = 0;
  };
  GpuFarInstanceSources3D(GpuResources &resources, JobSystem &jobs);
  ~GpuFarInstanceSources3D();
  [[nodiscard]] bool enabled() const;
  [[nodiscard]] bool shadowsEnabled() const;
  void clear();
  [[nodiscard]] bool prepare(std::uint64_t registry,
                             std::span<const GpuFarInstanceSource3D> sources,
                             std::string &error);
  [[nodiscard]] std::optional<float> farBegin(std::string_view id) const;
  [[nodiscard]] GpuInstanceStream3D *stream(std::string_view id);
  [[nodiscard]] bool dispatch(RenderCommands &, std::string_view id,
                              const BgfxCameraFrame3D &, Vec3 lodPosition,
                              float minimumDistance, float maximumDistance,
                              std::uint32_t indexCount,
                              std::uint32_t firstIndex, std::string &error);
  [[nodiscard]] const Statistics &statistics() const;

private:
  struct State;
  std::unique_ptr<State> state_;
};
} // namespace demi::runtime::render
