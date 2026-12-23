#include "demi/runtime/render/bgfx3d/FoliageVolumeRenderer3D.h"
#include "demi/runtime/diagnostics/DeviceLog.h"
#include "demi/runtime/profiling/RuntimeProfiler.h"
#include "demi/runtime/render/bgfx3d/FoliageBrickBindings3D.h"
#include "demi/runtime/render/bgfx3d/FoliageTileHierarchy3D.h"
#include "demi/runtime/render/bgfx3d/MeshSurface3D.h"
#include "demi/runtime/render/bgfx3d/MeshTransform3D.h"
#include "demi/runtime/render/bgfx3d/ModelLodSampling3D.h"
#include "demi/runtime/render/bgfx3d/PrimitiveMeshFactory3D.h"
#include "demi/runtime/render/bgfx3d/SceneVisibility3D.h"
#include "demi/runtime/scene/components/3dcomponents/MeshInstances3DComponent.h"
#include "demi/runtime/terrain/TerrainScatterBatches.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <map>
#include <numbers>
#include <stdexcept>
#include <stop_token>
#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace demi::runtime::render {
namespace {
constexpr std::size_t FallbackResidentBytes = 1024U * 1024U * 1024U;
constexpr std::size_t PreparationReserve = 16U * 1024U * 1024U;
constexpr std::size_t UploadBytesPerPresentation = 4U * 1024U * 1024U;
constexpr float MaximumProjectedError = 1.5F;
constexpr float BlendProjectedError = MaximumProjectedError * 1.5F;
// Small groups use the shared instanced VoxelTile; unique aggregate bricks are
// only worthwhile once they replace a meaningful number of source instances.
constexpr std::size_t MinimumAggregateInstances = 16;

// Projected-error coverage: 1 at or below the switch error, fading to 0 at
// the wider crossfade threshold.
float tierCoverage(const float error) {
  if (error <= MaximumProjectedError)
    return 1.0F;
  if (error >= BlendProjectedError)
    return 0.0F;
  return (BlendProjectedError - error) /
         (BlendProjectedError - MaximumProjectedError);
}
float transitionDither(const float coverage) {
  return std::min(std::round(coverage * 16.0F) / 16.0F, 15.0F / 16.0F);
}

// The foliage cache allocates on demand, so its limit is an admission cap, not
// an eager reservation. Reserve a quarter of physical RAM (at least 1 GiB) for
// the OS and other programs and allow foliage to grow into the rest.
std::size_t defaultFoliageResidentBytes() {
#if defined(__unix__) || defined(__APPLE__)
  const long pages = sysconf(_SC_PHYS_PAGES);
  const long pageSize = sysconf(_SC_PAGE_SIZE);
  if (pages > 0 && pageSize > 0) {
    const std::uint64_t total =
        static_cast<std::uint64_t>(pages) * static_cast<std::uint64_t>(pageSize);
    const std::uint64_t reserve =
        std::max<std::uint64_t>(1024ULL * 1024ULL * 1024ULL, total / 4ULL);
    if (total > reserve)
      return static_cast<std::size_t>(total - reserve);
  }
#endif
  return FallbackResidentBytes;
}

bool same(Vec3 a, Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
bool sameTransform(const WorldTransform3D &a, const WorldTransform3D &b) {
  return same(a.position, b.position) && same(a.rotation, b.rotation) &&
         same(a.scale, b.scale);
}
float scaleOf(const WorldTransform3D &transform) {
  return std::max({std::abs(transform.scale.x), std::abs(transform.scale.y),
                   std::abs(transform.scale.z)});
}
Vec3 centerOf(const MeshBounds3D &bounds) {
  return {(bounds.minimum.x + bounds.maximum.x) * .5F,
          (bounds.minimum.y + bounds.maximum.y) * .5F,
          (bounds.minimum.z + bounds.maximum.z) * .5F};
}
float distanceTo(Vec3 a, Vec3 b) {
  return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}
struct LodProjection3D {
  float height = 0;
  float tangent = 0;
  float orthographicSize = 1;
  bool perspective = true;
  float pixelsPerUnit(const float distance) const {
    if (height == 0) {
      return std::numeric_limits<float>::infinity();
    }
    if (!perspective) {
      return height / std::max(orthographicSize, .0001F);
    }
    return height /
           (2 * std::max(tangent, .0001F) * std::max(distance, .0001F));
  }
};
LodProjection3D lodProjection(const BgfxCameraFrame3D &camera) {
  return {
      .height = static_cast<float>(effectiveModelLodPixelHeight3D(camera)),
      .tangent = std::tan(camera.camera.fov * std::numbers::pi_v<float> / 360.F),
      .orthographicSize = camera.camera.orthographicSize,
      .perspective = camera.camera.perspective,
  };
}
} // namespace

struct FoliageVolumeRenderer3D::State {
  struct WorkResult {
    FoliageTileHierarchy3D hierarchy;
  };
  struct Work {
    std::shared_ptr<WorkResult> result = std::make_shared<WorkResult>();
    std::stop_source cancellation;
    JobHandle job;
  };
  struct Prototype {
    std::shared_ptr<const FoliageVoxelVolume3D> volume;
    std::unique_ptr<FoliageVoxelBrick3D> gpu;
    bool visited = false;
  };
  struct PreparedNode {
    Vec3 center;
    float radius = 0;
    float nearestDistance = 0;
    float aggregateCoverage = 0;
  };
  struct PreparedCopy {
    WorldTransform3D transform;
    Vec3 sphereCenter;
    float sphereRadius = 0;
    float scale = 1;
    float positionDistance = 0;
    float voxelCoverage = 0;
  };
  struct SelectionKey {
    Vec3 cameraPosition;
    float pixelHeight = 0;
    float tangent = 0;
    float orthographicSize = 0;
    float cullDistance = 0;
    bool perspective = true;
    bool operator==(const SelectionKey &other) const {
      return cameraPosition.x == other.cameraPosition.x &&
             cameraPosition.y == other.cameraPosition.y &&
             cameraPosition.z == other.cameraPosition.z &&
             pixelHeight == other.pixelHeight && tangent == other.tangent &&
             orthographicSize == other.orthographicSize &&
             cullDistance == other.cullDistance &&
             perspective == other.perspective;
    }
  };
  struct Entry {
    std::uint64_t revision = 0;
    Vec3 meshSize;
    std::shared_ptr<Prototype> prototype;
    std::vector<PreparedNode> preparedNodes;
    std::vector<PreparedCopy> preparedCopies;
    SelectionKey selectionKey;
    WorldTransform3D preparedOwner{};
    Vec3 preparedMeshSize;
    std::uint64_t preparedPresentation = 0;
    bool preparedValid = false;
    bool selectionValid = false;
    std::shared_ptr<Work> work;
    FoliageTileHierarchy3D hierarchy;
    std::vector<std::unique_ptr<FoliageVoxelBrick3D>> meshes;
    std::vector<std::uint64_t> lastUsed;
    std::size_t bytes = PreparationReserve;
    bool visited = false;
    bool ready = false;
    bool failed = false;
    std::uint64_t retryAfter = 0;
  };
  State(GpuResources &r, JobSystem &j) : resources(r), jobs(j), atlas(r) {}
  GpuResources &resources;
  JobSystem &jobs;
  FoliageBrickAtlas3D atlas;
  std::uint64_t presentation = 0;
  std::size_t uploadedBytesThisPresentation = 0;
  std::size_t tileUploadsThisPresentation = 0;
  std::size_t tileEvictionsThisPresentation = 0;
  std::size_t selectionPreparationsThisPresentation = 0;
  std::size_t tileBudgetMisses = 0;
  bool enabled = true;
  std::size_t maximumResidentBytes = FallbackResidentBytes;
  std::uint64_t registry = 0;
  std::map<std::string, Entry, std::less<>> entries;
  std::map<const FoliageVoxelVolume3D *, std::shared_ptr<Prototype>> prototypes;
  std::vector<std::shared_ptr<Work>> retired;

  [[nodiscard]] bool admitUpload(std::size_t bytes) const {
    return bytes <= UploadBytesPerPresentation &&
           uploadedBytesThisPresentation + bytes <= UploadBytesPerPresentation;
  }
  bool evictOneTile() {
    Entry *oldestEntry = nullptr;
    std::size_t oldestIndex = 0;
    std::uint64_t oldestStamp = std::numeric_limits<std::uint64_t>::max();
    for (auto &[id, entry] : entries) {
      (void)id;
      for (std::size_t index = 0; index < entry.meshes.size(); ++index) {
        if (!entry.meshes[index])
          continue;
        const std::uint64_t stamp =
            index < entry.lastUsed.size() ? entry.lastUsed[index] : 0;
        if (stamp < oldestStamp) {
          oldestStamp = stamp;
          oldestEntry = &entry;
          oldestIndex = index;
        }
      }
    }
    if (oldestEntry == nullptr || oldestStamp >= presentation)
      return false;
    oldestEntry->meshes[oldestIndex].reset();
    ++tileEvictionsThisPresentation;
    return true;
  }
  [[nodiscard]] const FoliageVoxelBrick3D *uploadTile(Entry &entry,
                                                      const std::size_t index) {
    if (index >= entry.meshes.size())
      return nullptr;
    if (entry.meshes[index]) {
      if (index < entry.lastUsed.size())
        entry.lastUsed[index] = presentation;
      return entry.meshes[index].get();
    }
    auto &volume = entry.hierarchy.nodes[index].volume;
    if (!volume)
      return nullptr;
    const std::size_t bytes = volume->cells.size() * sizeof(std::uint32_t);
    if (!admitUpload(bytes)) {
      ++tileBudgetMisses;
      return nullptr;
    }
    for (int attempt = 0; attempt < 2; ++attempt) {
      std::string error;
      auto gpu = std::make_unique<FoliageVoxelBrick3D>(atlas);
      if (gpu->upload(*volume, error)) {
        uploadedBytesThisPresentation += bytes;
        ++tileUploadsThisPresentation;
        entry.meshes[index] = std::move(gpu);
        if (index < entry.lastUsed.size())
          entry.lastUsed[index] = presentation;
        return entry.meshes[index].get();
      }
      if (attempt == 0 && evictOneTile()) {
        continue;
      }
      deviceLog(deviceLogMessage(
          "render", "Foliage tile upload deferred: " + error));
      ++tileBudgetMisses;
      return nullptr;
    }
    return nullptr;
  }
};

FoliageVolumeRenderer3D::FoliageVolumeRenderer3D(GpuResources &resources,
                                                 JobSystem &jobs)
    : state_(std::make_unique<State>(resources, jobs)), boundsMesh_(resources) {
  state_->maximumResidentBytes = defaultFoliageResidentBytes();
  const auto *override = std::getenv("DEMI_FOLIAGE_VOXELS");
  state_->enabled = override == nullptr || std::string_view(override) != "0";
  state_->enabled = state_->enabled && resources.shaderBackend() != "opengles";
  if (const char *cache = std::getenv("DEMI_FOLIAGE_CACHE_MIB")) {
    std::size_t mib = 0;
    const std::string_view value(cache);
    const auto parsed =
        std::from_chars(value.data(), value.data() + value.size(), mib);
    if (parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size() &&
        mib > 0 &&
        mib <= std::numeric_limits<std::size_t>::max() / (1024U * 1024U)) {
      state_->maximumResidentBytes = mib * 1024U * 1024U;
    } else {
      throw std::invalid_argument(
          "DEMI_FOLIAGE_CACHE_MIB must be a positive MiB count");
    }
  }
  state_->atlas.setMaximumBytes(state_->maximumResidentBytes);
}
FoliageVolumeRenderer3D::~FoliageVolumeRenderer3D() {
  clear();
  for (const auto &work : state_->retired) {
    try {
      work->job.wait();
    } catch (...) {
      // Shutdown discards cancelled unpublished work after joining its
      // lifetime.
    }
  }
}
void FoliageVolumeRenderer3D::clear() {
  for (auto &[id, entry] : state_->entries) {
    if (entry.work) {
      entry.work->cancellation.request_stop();
      state_->retired.push_back(std::move(entry.work));
    }
  }
  state_->entries.clear();
  state_->prototypes.clear();
  state_->atlas.clear();
  boundsMesh_.clear();
  for (auto *program : {&voxelProgram_, &voxelInstancedProgram_,
                        &voxelDepthProgram_, &voxelInstancedDepthProgram_}) {
    if (*program) {
      state_->resources.destroy(*program);
      *program = {};
    }
  }
  for (auto *uniform : {&gridUniform_, &rayUniform_, &atlasUniform_}) {
    if (*uniform) {
      state_->resources.destroy(*uniform);
      *uniform = {};
    }
  }
}

FoliageVolumeStatistics3D
FoliageVolumeRenderer3D::statistics() const {
  FoliageVolumeStatistics3D result;
  for (const auto &[id, entry] : state_->entries) {
    (void)id;
    result.totalTiles += entry.hierarchy.nodes.size();
    for (const auto &mesh : entry.meshes)
      if (mesh)
        ++result.uploadedTiles;
  }
  result.tileUploadsThisPresentation = state_->tileUploadsThisPresentation;
  result.tileEvictionsThisPresentation = state_->tileEvictionsThisPresentation;
  result.selectionPreparationsThisPresentation =
      state_->selectionPreparationsThisPresentation;
  result.budgetMisses = state_->tileBudgetMisses;
  return result;
}

bool FoliageVolumeRenderer3D::beginPresentation(
    const World &world,
    std::span<const MeshInstancePreparation3D::EntitySource> sources,
    const PrototypeResolver &resolve, std::string &error) {
  ProfileScope scope("Renderer3D.foliage.prepare");
  auto &state = *state_;
  ++state.presentation;
  state.uploadedBytesThisPresentation = 0;
  state.tileUploadsThisPresentation = 0;
  state.tileEvictionsThisPresentation = 0;
  state.selectionPreparationsThisPresentation = 0;
  state.tileBudgetMisses = 0;
  if (!state.enabled) {
    return true;
  }
  const auto identity = world.entities.componentRegistry().identity();
  if (state.registry != identity) {
    clear();
    state.registry = identity;
  }
  std::erase_if(state.retired,
                [](const auto &work) { return work->job.ready(); });
  std::size_t charged = state.retired.size() * PreparationReserve;
  std::size_t pending = state.retired.size();
  for (auto &[id, entry] : state.entries) {
    entry.visited = false;
    charged += entry.bytes;
    pending += entry.work ? 1U : 0U;
  }
  for (auto &[key, prototype] : state.prototypes) {
    prototype->visited = false;
  }
  std::size_t budgetMisses = 0;
  for (const auto &source : sources) {
    const auto *marker = source.entity->component<TerrainScatterBatch>();
    if (!source.entity->enabled || !source.instances || !source.mesh ||
        !marker || !marker->hierarchical || source.animation || source.relief ||
        source.dentable || source.fade || !source.dents.empty() ||
        !source.mesh->vertices.empty() || source.mesh->wireframe ||
        !source.mesh->material.empty() || !source.mesh->texture.empty()) {
      continue;
    }
    const auto surface = resolveMeshSurface3D(*source.mesh, nullptr);
    const bool fullOpacity = surface.opacity == 1.F &&
                             source.mesh->color.a == 1.F &&
                             surface.baseColor[3] == 1.F;
    if (surface.transparent() || !fullOpacity) {
      continue;
    }
    auto volume = resolve(source.mesh->model);
    if (!volume) {
      continue;
    }
    auto existing = state.entries.find(source.entity->id);
    if (existing != state.entries.end()) {
      auto &entry = existing->second;
      if (entry.revision != source.instances->contentRevision() ||
          entry.prototype->volume != volume ||
          !same(entry.meshSize, source.mesh->size)) {
        charged -= entry.bytes;
        if (entry.work) {
          entry.work->cancellation.request_stop();
          state.retired.push_back(std::move(entry.work));
          charged += PreparationReserve;
        }
        state.entries.erase(existing);
        existing = state.entries.end();
      }
    }
    if (existing == state.entries.end()) {
      const std::size_t pendingLimit =
          std::max<std::size_t>(2, state.jobs.workerCount());
      if (pending >= pendingLimit ||
          charged + PreparationReserve > state.maximumResidentBytes) {
        ++budgetMisses;
        continue;
      }
      auto &prototype = state.prototypes[volume.get()];
      if (!prototype) {
        prototype = std::make_shared<State::Prototype>();
        prototype->volume = volume;
      }
      auto &entry = state.entries[source.entity->id];
      entry.revision = source.instances->contentRevision();
      entry.meshSize = source.mesh->size;
      entry.prototype = prototype;
      entry.work = std::make_shared<State::Work>();
      std::vector<WorldTransform3D> transforms;
      transforms.reserve(source.instances->transforms().size());
      for (const auto &[id, transform] : source.instances->transforms()) {
        transforms.push_back(transform);
      }
      auto output = entry.work->result;
      const auto stop = entry.work->cancellation.get_token();
      const auto size = entry.meshSize;
      entry.work->job = state.jobs.submit(
          [output, volume, transforms = std::move(transforms), size, stop] {
            output->hierarchy =
                buildFoliageTiles3D(*volume, transforms, size, stop);
          });
      existing = state.entries.find(source.entity->id);
      charged += PreparationReserve;
      ++pending;
    }
    existing->second.visited = true;
    existing->second.prototype->visited = true;
  }
  std::erase_if(state.entries, [&](auto &item) {
    auto &entry = item.second;
    if (entry.visited) {
      return false;
    }
    if (entry.work) {
      entry.work->cancellation.request_stop();
      state.retired.push_back(std::move(entry.work));
    }
    return true;
  });
  std::erase_if(state.prototypes,
                [](const auto &item) { return !item.second->visited; });

  if (!state.entries.empty() && !voxelProgram_) {
    voxelProgram_ = state.resources.createBuiltinProgram(
        BuiltinProgram::FoliageVoxel3D, error);
    voxelInstancedProgram_ = state.resources.createBuiltinProgram(
        BuiltinProgram::FoliageVoxel3DInstanced, error);
    voxelDepthProgram_ = state.resources.createBuiltinProgram(
        BuiltinProgram::FoliageVoxel3D, true, error);
    voxelInstancedDepthProgram_ = state.resources.createBuiltinProgram(
        BuiltinProgram::FoliageVoxel3DInstanced, true, error);
    gridUniform_ = state.resources.createUniform("u_foliageGrid",
                                                 UniformType::Vec4, 1, error);
    rayUniform_ = state.resources.createUniform("u_foliageRay",
                                                UniformType::Vec4, 1, error);
    atlasUniform_ = state.resources.createUniform("u_foliageAtlas",
                                                  UniformType::Vec4, 1, error);
    PrimitiveMeshData3D cube;
    if (!voxelProgram_ || !voxelInstancedProgram_ || !voxelDepthProgram_ ||
        !voxelInstancedDepthProgram_ || !gridUniform_ || !rayUniform_ ||
        !atlasUniform_ || !createPrimitiveMesh3D("cube", cube) ||
        !boundsMesh_.upload(cube.positions, cube.textureCoordinates,
                            cube.indices, 0xffffffffU, error)) {
      return false;
    }
  }
  std::size_t readySources = 0;
  for (auto &[id, entry] : state.entries) {
    if (entry.work && entry.work->job.ready()) {
      try {
        entry.work->job.wait();
      } catch (const std::exception &exception) {
        error = "Foliage volume preparation failed for " + id + ": " +
                exception.what();
        return false;
      }
      auto &result = *entry.work->result;
      const auto actualBytes = result.hierarchy.bytes();
      if (result.hierarchy.nodes.empty() ||
          charged - entry.bytes + actualBytes > state.maximumResidentBytes) {
        charged -= entry.bytes;
        entry.bytes = 0;
        entry.failed = true;
        entry.work.reset();
        ++budgetMisses;
        continue;
      }
      if (!entry.prototype->gpu) {
        if (state.presentation < entry.retryAfter) {
          continue;
        }
        const std::size_t bytes =
            entry.prototype->volume->cells.size() * sizeof(std::uint32_t);
        if (!state.admitUpload(bytes)) {
          ++budgetMisses;
          ++state.tileBudgetMisses;
          continue;
        }
        auto gpu = std::make_unique<FoliageVoxelBrick3D>(state.atlas);
        if (!gpu->upload(*entry.prototype->volume, error)) {
          deviceLog(deviceLogMessage(
              "render", "Foliage prototype upload deferred: " + error));
          error.clear();
          entry.retryAfter = state.presentation + 60;
          ++budgetMisses;
          continue;
        }
        state.uploadedBytesThisPresentation += bytes;
        entry.prototype->gpu = std::move(gpu);
      }
      entry.hierarchy = std::move(result.hierarchy);
      charged = charged - entry.bytes + actualBytes;
      entry.bytes = actualBytes;
      // Tiles stay CPU-owned and upload only when the camera selects them;
      // evicted GPU bricks can be re-uploaded from the retained volume.
      entry.meshes.resize(entry.hierarchy.nodes.size());
      entry.lastUsed.assign(entry.hierarchy.nodes.size(), 0);
      entry.work.reset();
      entry.ready = true;
    }
    readySources += entry.ready ? 1U : 0U;
  }
  RuntimeProfiler::setGauge("Renderer3D.foliage.atlas_gpu_bytes",
                            state.atlas.residentBytes());
  RuntimeProfiler::setGauge("Renderer3D.foliage.cache_budget_bytes",
                            state.maximumResidentBytes);
  RuntimeProfiler::setGauge("Renderer3D.foliage.resident_bytes", charged);
  RuntimeProfiler::setGauge("Renderer3D.foliage.pending_sources", pending);
  RuntimeProfiler::setGauge("Renderer3D.foliage.ready_sources", readySources);
  RuntimeProfiler::setGauge("Renderer3D.foliage.budget_misses", budgetMisses);
  return true;
}

bool FoliageVolumeRenderer3D::select(
    const Entity &entity, const WorldTransform3D &owner,
    const BgfxCameraFrame3D &frame, const BgfxCameraFrame3D &lodCamera,
    std::vector<std::size_t> &ordinaryCopies,
    std::vector<FoliageVolumeDraw3D> &draws,
    const SceneFrustum3D *frustumOverride) {
  auto found = state_->entries.find(entity.id);
  if (found == state_->entries.end() || !found->second.ready) {
    return false;
  }
  auto &entry = found->second;
  const auto &mesh = *entity.component<MeshRendererComponent>();
  const auto surface = resolveMeshSurface3D(mesh, nullptr);
  const Color tint{mesh.color.r * surface.baseColor[0],
                   mesh.color.g * surface.baseColor[1],
                   mesh.color.b * surface.baseColor[2], 1};
  const auto camera = lodCamera.lodPosition.value_or(lodCamera.position);
  const auto projection = lodProjection(lodCamera);
  std::unique_ptr<SceneFrustum3D> ownedFrustum;
  const SceneFrustum3D *frustum = frustumOverride;
  if (frustum == nullptr) {
    ownedFrustum = std::make_unique<SceneFrustum3D>(frame);
    frustum = ownedFrustum.get();
  }
  const auto &hierarchy = entry.hierarchy;
  const auto &prototype = *entry.prototype->volume;
  if (!entry.preparedValid ||
      entry.preparedPresentation != state_->presentation ||
      !sameTransform(entry.preparedOwner, owner) ||
      !same(entry.preparedMeshSize, mesh.size)) {
    const auto boundsCenter = centerOf(prototype.bounds);
    const auto boundsHalf = Vec3{
        (prototype.bounds.maximum.x - prototype.bounds.minimum.x) * .5F,
        (prototype.bounds.maximum.y - prototype.bounds.minimum.y) * .5F,
        (prototype.bounds.maximum.z - prototype.bounds.minimum.z) * .5F};
    entry.preparedCopies.resize(hierarchy.transforms.size());
    for (std::size_t index = 0; index < hierarchy.transforms.size();
         ++index) {
      auto transform =
          composeWorldTransform3D(owner, hierarchy.transforms[index]);
      transform.scale = {transform.scale.x * mesh.size.x,
                          transform.scale.y * mesh.size.y,
                          transform.scale.z * mesh.size.z};
      const auto scaledHalf = Vec3{
          boundsHalf.x * transform.scale.x,
          boundsHalf.y * transform.scale.y,
          boundsHalf.z * transform.scale.z};
      auto &prepared = entry.preparedCopies[index];
      prepared.transform = transform;
      prepared.sphereCenter = transformPoint3D(transform, boundsCenter);
      prepared.sphereRadius =
          std::sqrt(scaledHalf.x * scaledHalf.x +
                     scaledHalf.y * scaledHalf.y +
                     scaledHalf.z * scaledHalf.z);
      prepared.scale = scaleOf(transform);
    }
    entry.preparedOwner = owner;
    entry.preparedMeshSize = mesh.size;
    entry.preparedPresentation = state_->presentation;
    entry.preparedValid = true;
    entry.selectionValid = false;
  }
  const State::SelectionKey selectionKey{
      .cameraPosition = camera,
      .pixelHeight = projection.height,
      .tangent = projection.tangent,
      .orthographicSize = projection.orthographicSize,
      .cullDistance = mesh.cullDistance,
      .perspective = projection.perspective};
  if (!entry.selectionValid || !(entry.selectionKey == selectionKey)) {
    entry.preparedNodes.resize(hierarchy.nodes.size());
    for (std::size_t index = 0; index < hierarchy.nodes.size(); ++index) {
      const auto &node = hierarchy.nodes[index];
      const auto center = transformPoint3D(owner, centerOf(node.bounds));
      // Match SceneFrustum3D::visible(MeshBounds3D, transform) exactly.
      const Vec3 half{
          (node.bounds.maximum.x - node.bounds.minimum.x) * .5F *
              owner.scale.x,
          (node.bounds.maximum.y - node.bounds.minimum.y) * .5F *
              owner.scale.y,
          (node.bounds.maximum.z - node.bounds.minimum.z) * .5F *
              owner.scale.z};
      const float radius = std::sqrt(half.x * half.x + half.y * half.y +
                                      half.z * half.z);
      const float distance = distanceTo(camera, center);
      const float nearest = std::max(distance - radius, 0.F);
      const float error = node.geometricError * scaleOf(owner) *
                          projection.pixelsPerUnit(nearest);
      const bool crossesCullBoundary =
          mesh.cullDistance > 0 && distance + radius >= mesh.cullDistance;
      const float aggregateCoverage =
          node.count >= MinimumAggregateInstances && !crossesCullBoundary
              ? tierCoverage(error)
              : 0.0F;
      entry.preparedNodes[index] = {
          .center = center,
          .radius = radius,
          .nearestDistance = nearest,
          .aggregateCoverage = aggregateCoverage};
    }
    for (auto &prepared : entry.preparedCopies) {
      prepared.positionDistance =
          distanceTo(camera, prepared.transform.position);
      const float nearDistance =
          std::max(distanceTo(camera, prepared.sphereCenter) -
                        prepared.sphereRadius,
                    0.F);
      const float prototypeError =
          prototype.geometricError * prepared.scale *
          projection.pixelsPerUnit(nearDistance);
      prepared.voxelCoverage = tierCoverage(prototypeError);
    }
    entry.selectionKey = selectionKey;
    entry.selectionValid = true;
    ++state_->selectionPreparationsThisPresentation;
  }
  ordinaryCopies.clear();
  const auto visit = [&](auto &&self, std::size_t index) -> void {
    const auto &node = hierarchy.nodes[index];
    const auto &preparedNode = entry.preparedNodes[index];
    if (mesh.cullDistance > 0 &&
        preparedNode.nearestDistance >= mesh.cullDistance) {
      return;
    }
    if (!frustum->visibleSphere(preparedNode.center, preparedNode.radius)) {
      return;
    }
    if (preparedNode.aggregateCoverage >= 1.0F) {
      if (const FoliageVoxelBrick3D *brick =
              state_->uploadTile(entry, index)) {
        draws.push_back({brick, owner, tint, surface.roughness, node.count,
                         true, 0.0F});
        return;
      }
      // Residency is still catching up; use finer ready levels this frame so
      // the forest never disappears while a tile uploads.
    } else if (preparedNode.aggregateCoverage > 0.0F) {
      // Crossfade: keep finer geometry/source visible underneath while the
      // aggregate tile dissolves in over it.
      if (const FoliageVoxelBrick3D *brick =
              state_->uploadTile(entry, index)) {
        draws.push_back(
            {brick, owner, tint, surface.roughness, node.count, true,
             transitionDither(preparedNode.aggregateCoverage)});
      }
    }
    if (!node.leaf) {
      self(self, node.left);
      self(self, node.right);
      return;
    }
    for (std::size_t offset = node.first; offset < node.first + node.count;
         ++offset) {
      const auto copy = hierarchy.order[offset];
      const State::PreparedCopy &prepared = entry.preparedCopies[copy];
      if (mesh.cullDistance > 0 &&
          prepared.positionDistance >= mesh.cullDistance) {
        continue;
      }
      if (!frustum->visibleSphere(prepared.sphereCenter,
                                   prepared.sphereRadius)) {
        continue;
      }
      if (prepared.voxelCoverage >= 1.0F && entry.prototype->gpu) {
        draws.push_back({entry.prototype->gpu.get(), prepared.transform, tint,
                         surface.roughness, 1, false, 0.0F});
      } else if (prepared.voxelCoverage > 0.0F && entry.prototype->gpu) {
        draws.push_back({entry.prototype->gpu.get(), prepared.transform, tint,
                         surface.roughness, 1, false,
                         transitionDither(prepared.voxelCoverage)});
        ordinaryCopies.push_back(copy);
      } else {
        ordinaryCopies.push_back(copy);
      }
    }
  };
  visit(visit, 0);
  std::sort(ordinaryCopies.begin(), ordinaryCopies.end());
  return true;
}

bool FoliageVolumeRenderer3D::submit(
    std::span<const FoliageVolumeDraw3D> draws, RenderCommands &commands,
    const BgfxCameraFrame3D &frame, SamplerHandle sampler,
    std::span<const DrawUniformValue> lighting, std::uint32_t &drawCount,
    std::uint32_t &triangles, std::string &error) {
  batches_.reset();
  std::size_t aggregateTiles = 0;
  std::size_t voxelInstances = 0;
  std::size_t transitionTiles = 0;
  std::size_t representedInstances = 0;
  FoliageBrickBindings3D bindings(commands, gridUniform_, rayUniform_,
                                  atlasUniform_, frame);
  std::map<const FoliageVoxelBrick3D *,
           std::vector<const FoliageVolumeDraw3D *>>
      groups;
  for (const auto &draw : draws) {
    groups[draw.brick].push_back(&draw);
    aggregateTiles += draw.aggregate ? 1U : 0U;
    voxelInstances += draw.aggregate ? 0U : 1U;
    transitionTiles += draw.dither > 0.0F ? 1U : 0U;
    representedInstances += draw.sourceInstances;
  }
  if (frame.pass == BgfxCameraPass3D::Color) {
    const auto residency = statistics();
    RuntimeProfiler::setGauge("Renderer3D.foliage.aggregate_tiles",
                              aggregateTiles);
    RuntimeProfiler::setGauge("Renderer3D.foliage.voxel_tiles",
                              voxelInstances);
    RuntimeProfiler::setGauge("Renderer3D.foliage.transition_tiles",
                              transitionTiles);
    RuntimeProfiler::setGauge("Renderer3D.foliage.represented_instances",
                              representedInstances);
    RuntimeProfiler::setGauge("Renderer3D.foliage.total_tiles",
                              residency.totalTiles);
    RuntimeProfiler::setGauge("Renderer3D.foliage.uploaded_tiles",
                              residency.uploadedTiles);
    RuntimeProfiler::setGauge("Renderer3D.foliage.uploaded_bytes",
                              state_->uploadedBytesThisPresentation);
    RuntimeProfiler::setGauge(
        "Renderer3D.foliage.tile_uploads_this_presentation",
        residency.tileUploadsThisPresentation);
    RuntimeProfiler::setGauge(
        "Renderer3D.foliage.tile_evictions_this_presentation",
        residency.tileEvictionsThisPresentation);
    RuntimeProfiler::setGauge("Renderer3D.foliage.tile_budget_misses",
                              residency.budgetMisses);
  }
  if (draws.empty()) {
    return true;
  }
  for (const auto &[brick, group] : groups) {
    batches_.reset();
    bindings.bind(*brick);
    const auto &bounds = brick->bounds;
    const WorldTransform3D box{centerOf(bounds),
                                 {},
                                 {bounds.maximum.x - bounds.minimum.x,
                                  bounds.maximum.y - bounds.minimum.y,
                                  bounds.maximum.z - bounds.minimum.z}};
    std::array<float, 4> lastTint{};
    float lastRoughness = -1.0F;
    float lastDither = -1.0F;
    std::size_t lastGroup = 0;
    bool hasLast = false;
    for (const auto *draw : group) {
      const std::array<float, 4> tint{draw->tint.r, draw->tint.g,
                                       draw->tint.b, 1.0F};
      const auto transform = composeWorldTransform3D(draw->transform, box);
      const auto matrix = composeMeshTransform3D(transform, {1, 1, 1});
      if (hasLast && lastTint == tint &&
          lastRoughness == draw->roughness && lastDither == draw->dither) {
        batches_.appendTransform(lastGroup, matrix);
      } else {
        lastGroup = batches_.add(boundsMesh_, brick->texture, tint,
                                  {0, draw->roughness, 0, 0}, false, matrix,
                                  draw->dither);
        lastTint = tint;
        lastRoughness = draw->roughness;
        lastDither = draw->dither;
        hasLast = true;
      }
    }
    if (!batches_.flush(bindings, frame.viewId,
                        frame.outputAnalyticDepth ? voxelDepthProgram_
                                                  : voxelProgram_,
                        frame.outputAnalyticDepth ? voxelInstancedDepthProgram_
                                                  : voxelInstancedProgram_,
                        sampler,
                        {.depthTest = DepthTest::Less,
                         .cull = CullMode::None,
                         .writeDepth = true},
                        lighting, drawCount, triangles, error)) {
      return false;
    }
  }
  return true;
}
} // namespace demi::runtime::render
