#include "demi/runtime/render/bgfx3d/GpuFarInstanceSources3D.h"
#include "demi/runtime/diagnostics/DeviceLog.h"
#include "demi/runtime/profiling/RuntimeProfiler.h"
#include "demi/runtime/render/bgfx3d/MeshTransform3D.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <stop_token>

namespace demi::runtime::render {
namespace {
constexpr std::size_t MaximumGpuBytes = 512U * 1024U * 1024U;
bool same(Vec3 a, Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
bool same(const WorldTransform3D &a, const WorldTransform3D &b) {
  return same(a.position, b.position) && same(a.rotation, b.rotation) &&
         same(a.scale, b.scale);
}
bool finite(const GpuInstanceRecord3D &record) {
  return std::all_of(record.transform.begin(), record.transform.end(),
                     [](float v) { return std::isfinite(v); }) &&
         std::all_of(record.bounds.begin(), record.bounds.end(),
                     [](float v) { return std::isfinite(v); });
}
std::vector<GpuInstanceRecord3D>
prepareRecords(const MeshInstances3DComponent &instances,
               WorldTransform3D owner, Vec3 size, MeshBounds3D bounds,
               float wind, std::stop_token stop) {
  std::vector<GpuInstanceRecord3D> result;
  result.reserve(instances.transforms().size());
  const Vec3 center{(bounds.minimum.x + bounds.maximum.x) * .5F,
                    (bounds.minimum.y + bounds.maximum.y) * .5F,
                    (bounds.minimum.z + bounds.maximum.z) * .5F};
  const Vec3 extent{(bounds.maximum.x - bounds.minimum.x) * .5F,
                    (bounds.maximum.y - bounds.minimum.y) * .5F,
                    (bounds.maximum.z - bounds.minimum.z) * .5F};
  const bool unrotated = same(owner.rotation, {});
  for (const auto &[id, local] : instances.transforms()) {
    if ((result.size() & 255U) == 0 && stop.stop_requested()) {
      return {};
    }
    auto world = local;
    if (unrotated) {
      world.position = transformPoint3D(owner, local.position);
      world.scale = {owner.scale.x * local.scale.x,
                     owner.scale.y * local.scale.y,
                     owner.scale.z * local.scale.z};
    } else {
      world = composeWorldTransform3D(owner, local);
    }
    GpuInstanceRecord3D record{.transform =
                                   composeMeshTransform3D(world, size)};
    world.scale = {world.scale.x * size.x, world.scale.y * size.y,
                   world.scale.z * size.z};
    const auto position = transformPoint3D(world, center);
    const Vec3 scaledExtent{extent.x * world.scale.x, extent.y * world.scale.y,
                            extent.z * world.scale.z};
    const auto radius = std::sqrt(scaledExtent.x * scaledExtent.x +
                                  scaledExtent.y * scaledExtent.y +
                                  scaledExtent.z * scaledExtent.z) +
                        wind;
    record.bounds = {position.x, position.y, position.z, radius};
    if (!finite(record)) {
      return {};
    }
    result.push_back(record);
  }
  return result;
}
} // namespace
struct GpuFarInstanceSources3D::State {
  struct Work {
    std::stop_source stop;
    std::vector<GpuInstanceRecord3D> records;
    JobHandle job;
  };
  struct Entry {
    std::uint64_t revision = 0;
    WorldTransform3D owner;
    Vec3 size;
    MeshBounds3D bounds;
    float wind = 0;
    float farBegin = 0;
    std::size_t reservedBytes = 0;
    bool visited = false;
    bool failed = false;
    std::shared_ptr<Work> work;
    std::unique_ptr<GpuInstanceStream3D> stream;
  };
  State(GpuResources &r, JobSystem &j) : resources(r), jobs(j), compaction(r) {}
  GpuResources &resources;
  JobSystem &jobs;
  GpuInstanceCompaction3D compaction;
  std::uint64_t registry = 0;
  bool enabled = true;
  bool shadowsEnabled = true;
  std::map<std::string, Entry, std::less<>> entries;
  std::vector<std::shared_ptr<Work>> retired;
  Statistics statistics;
};
GpuFarInstanceSources3D::GpuFarInstanceSources3D(GpuResources &resources,
                                                 JobSystem &jobs)
    : state_(std::make_unique<State>(resources, jobs)) {
  const auto *flag = std::getenv("DEMI_GPU_INSTANCE_CULL");
  state_->enabled = state_->compaction.supported() &&
                    (!flag || std::string_view(flag) != "0");
  const auto *shadowFlag = std::getenv("DEMI_GPU_SHADOW_CULL");
  state_->shadowsEnabled = !shadowFlag || std::string_view(shadowFlag) != "0";
}
GpuFarInstanceSources3D::~GpuFarInstanceSources3D() {
  clear();
  for (const auto &work : state_->retired) {
    try {
      work->job.wait();
    } catch (...) { /* Discard unpublished work on shutdown. */
    }
  }
}
bool GpuFarInstanceSources3D::enabled() const { return state_->enabled; }
bool GpuFarInstanceSources3D::shadowsEnabled() const {
  return state_->enabled && state_->shadowsEnabled;
}
void GpuFarInstanceSources3D::clear() {
  for (auto &[id, entry] : state_->entries) {
    if (entry.work) {
      entry.work->stop.request_stop();
      state_->retired.push_back(std::move(entry.work));
    }
  }
  state_->entries.clear();
  state_->compaction.clear();
}
bool GpuFarInstanceSources3D::prepare(
    std::uint64_t registry, std::span<const GpuFarInstanceSource3D> sources,
    std::string &error) {
  ProfileScope scope("Renderer3D.gpu_far.prepare");
  auto &state = *state_;
  state.statistics = {};
  if (!state.enabled) {
    return true;
  }
  if (state.registry != registry) {
    clear();
    state.registry = registry;
  }
  std::erase_if(state.retired,
                [](const auto &work) { return work->job.ready(); });
  std::size_t pending = state.retired.size();
  std::size_t reserved = 0;
  for (auto &[id, entry] : state.entries) {
    entry.visited = false;
    pending += entry.work ? 1U : 0U;
    reserved += entry.reservedBytes;
  }
  for (const auto &source : sources) {
    auto found = state.entries.find(source.id);
    if (found != state.entries.end()) {
      auto &entry = found->second;
      const bool unchanged =
          entry.revision == source.instances->contentRevision() &&
          same(entry.owner, source.owner) &&
          same(entry.size, source.meshSize) &&
          same(entry.bounds.minimum, source.bounds.minimum) &&
          same(entry.bounds.maximum, source.bounds.maximum) &&
          entry.wind == source.windExpansion;
      if (!unchanged) {
        reserved -= entry.reservedBytes;
        if (entry.work) {
          entry.work->stop.request_stop();
          state.retired.push_back(std::move(entry.work));
        }
        state.entries.erase(found);
        found = state.entries.end();
      }
    }
    if (found == state.entries.end()) {
      const auto count = source.instances->transforms().size();
      const auto bytes = count * 144 + 48;
      if (pending >= 2 || bytes > MaximumGpuBytes ||
          reserved + bytes > MaximumGpuBytes) {
        continue;
      }
      auto &entry = state.entries[std::string(source.id)];
      entry.revision = source.instances->contentRevision();
      entry.owner = source.owner;
      entry.size = source.meshSize;
      entry.bounds = source.bounds;
      entry.wind = source.windExpansion;
      entry.reservedBytes = bytes;
      entry.work = std::make_shared<State::Work>();
      auto work = entry.work;
      auto snapshot = *source.instances;
      const auto owner = source.owner;
      const auto size = source.meshSize;
      const auto bounds = source.bounds;
      const auto wind = source.windExpansion;
      work->job = state.jobs.submit(
          [work, snapshot = std::move(snapshot), owner, size, bounds, wind] {
            work->records = prepareRecords(snapshot, owner, size, bounds, wind,
                                           work->stop.get_token());
          });
      found = state.entries.find(source.id);
      ++pending;
      reserved += bytes;
    }
    auto &entry = found->second;
    entry.visited = true;
    entry.farBegin = source.farBegin;
    if (entry.work && entry.work->job.ready()) {
      entry.work->job.wait();
      if (!entry.work->records.empty()) {
        auto stream = std::make_unique<GpuInstanceStream3D>(state.resources);
        if (stream->initialize(entry.work->records, error)) {
          state.statistics.uploadedRecords += stream->count();
          entry.stream = std::move(stream);
        } else {
          deviceLog(deviceLogMessage(
              "render", "GPU instance source kept on CPU: " + error));
          error.clear();
          entry.failed = true;
          entry.reservedBytes = 0;
        }
      } else {
        entry.failed = true;
        entry.reservedBytes = 0;
      }
      entry.work.reset();
    }
  }
  std::erase_if(state.entries, [&](auto &item) {
    auto &entry = item.second;
    if (entry.visited) {
      return false;
    }
    if (entry.work) {
      entry.work->stop.request_stop();
      state.retired.push_back(std::move(entry.work));
    }
    return true;
  });
  for (const auto &[id, entry] : state.entries) {
    state.statistics.readySources += entry.stream ? 1U : 0U;
    state.statistics.pendingSources += entry.work ? 1U : 0U;
    state.statistics.sourceRecords += entry.stream ? entry.stream->count() : 0;
    state.statistics.allocatedBytes += entry.stream ? entry.stream->bytes() : 0;
  }
  if (state.statistics.readySources > 0 &&
      !state.compaction.initialize(error)) {
    deviceLog(deviceLogMessage(
        "render", "GPU instance compaction unavailable: " + error));
    error.clear();
    state.enabled = false;
    clear();
    state.statistics = {};
  }
  RuntimeProfiler::setGauge("Renderer3D.gpu_far.enabled",
                            state.enabled ? 1 : 0);
  RuntimeProfiler::setGauge("Renderer3D.gpu_far.ready_sources",
                            state.statistics.readySources);
  RuntimeProfiler::setGauge("Renderer3D.gpu_far.pending_sources",
                            state.statistics.pendingSources);
  RuntimeProfiler::setGauge("Renderer3D.gpu_far.source_records",
                            state.statistics.sourceRecords);
  RuntimeProfiler::setGauge("Renderer3D.gpu_far.uploaded_records",
                            state.statistics.uploadedRecords);
  RuntimeProfiler::setGauge("Renderer3D.gpu_far.gpu_bytes",
                            state.statistics.allocatedBytes);
  return true;
}
std::optional<float>
GpuFarInstanceSources3D::farBegin(std::string_view id) const {
  const auto found = state_->entries.find(id);
  return found == state_->entries.end() || !found->second.stream
             ? std::nullopt
             : std::make_optional(found->second.farBegin);
}
GpuInstanceStream3D *GpuFarInstanceSources3D::stream(std::string_view id) {
  const auto found = state_->entries.find(id);
  return found == state_->entries.end() ? nullptr : found->second.stream.get();
}
bool GpuFarInstanceSources3D::dispatch(
    RenderCommands &commands, std::string_view id,
    const BgfxCameraFrame3D &frame, Vec3 lodPosition, float minimumDistance,
    float maximumDistance, std::uint32_t indexCount, std::uint32_t firstIndex,
    std::string &error) {
  auto *data = stream(id);
  if (!data) {
    error = "GPU far-instance source is not ready";
    return false;
  }
  if (!state_->compaction.dispatch(commands, *data, frame, lodPosition,
                                   minimumDistance, maximumDistance, indexCount,
                                   firstIndex, error)) {
    return false;
  }
  state_->statistics.dispatches += 3;
  if (frame.pass == BgfxCameraPass3D::Shadow) {
    state_->statistics.shadowDispatches += 3;
  }
  return true;
}
const GpuFarInstanceSources3D::Statistics &
GpuFarInstanceSources3D::statistics() const {
  return state_->statistics;
}
} // namespace demi::runtime::render
