#include "demi/runtime/terrain/TerrainFoliageHierarchy.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace demi::runtime {
namespace {

float distanceSquared(const Vec3 &left, const Vec3 &right) {
  const float x = left.x - right.x;
  const float y = left.y - right.y;
  const float z = left.z - right.z;
  return x * x + y * y + z * z;
}

void bounds(std::span<const TerrainFoliageInstance> instances,
            std::span<const std::size_t> indices, Vec3 &center, float &radius) {
  if (indices.empty()) {
    center = {};
    radius = 0.0F;
    return;
  }
  Vec3 minimum = instances[indices.front()].position;
  Vec3 maximum = minimum;
  for (const auto index : indices) {
    const auto &position = instances[index].position;
    minimum.x = std::min(minimum.x, position.x);
    minimum.y = std::min(minimum.y, position.y);
    minimum.z = std::min(minimum.z, position.z);
    maximum.x = std::max(maximum.x, position.x);
    maximum.y = std::max(maximum.y, position.y);
    maximum.z = std::max(maximum.z, position.z);
  }
  center = {(minimum.x + maximum.x) * 0.5F,
            (minimum.y + maximum.y) * 0.5F,
            (minimum.z + maximum.z) * 0.5F};
  float radiusSquared = 0.0F;
  for (const auto index : indices) {
    const float distance = std::sqrt(
        distanceSquared(center, instances[index].position));
    radiusSquared = std::max(radiusSquared,
                             (distance + instances[index].radius) *
                                 (distance + instances[index].radius));
  }
  radius = std::sqrt(radiusSquared);
}

} // namespace

TerrainFoliageHierarchy::TerrainFoliageHierarchy() : TerrainFoliageHierarchy(Settings{}) {}

TerrainFoliageHierarchy::TerrainFoliageHierarchy(Settings settings)
    : settings_(settings) {}

void TerrainFoliageHierarchy::rebuild(
    std::span<const TerrainFoliageInstance> instances) {
  instances_.assign(instances.begin(), instances.end());
  tiles_.clear();
  childLinks_.clear();
  instanceLinks_.clear();
  prototypeLinks_.clear();
  if (instances_.empty())
    return;

  // Reserve the quadtree envelope up front so a large cooked foliage
  // population does not repeatedly move the hierarchy's backing arrays.
  const std::size_t estimatedTiles =
      std::min<std::size_t>(instances_.size() * 2, 1'000'000);
  tiles_.reserve(estimatedTiles);
  childLinks_.reserve(estimatedTiles);
  // An instance belongs to exactly one leaf. Ancestors use prototypeLinks_,
  // avoiding the former instances-times-depth memory multiplier.
  instanceLinks_.reserve(instances_.size());
  prototypeLinks_.reserve(std::min<std::size_t>(instances_.size(), 1'000'000));

  std::vector<std::size_t> indices(instances_.size());
  std::iota(indices.begin(), indices.end(), 0);
  const auto build = [&](auto &&self, std::span<const std::size_t> members,
                         std::size_t depth) -> std::uint32_t {
    TerrainFoliageTile tile;
    tile.firstInstance = instanceLinks_.size();
    tile.instanceCount = members.size();
    tile.depth = static_cast<std::uint8_t>(std::min(depth, std::size_t{255}));
    bounds(instances_, members, tile.center, tile.radius);
    const auto tileIndex = static_cast<std::uint32_t>(tiles_.size());
    tiles_.push_back(tile);

    if (members.size() <= settings_.maxInstancesPerLeaf ||
        depth >= settings_.maxDepth || tile.radius <= settings_.leafSize) {
      tiles_[tileIndex].firstInstance = instanceLinks_.size();
      for (const auto member : members)
        instanceLinks_.push_back(static_cast<std::uint32_t>(member));
      const auto prototypeStart = prototypeLinks_.size();
      for (const auto member : members) {
        const auto prototype = instances_[member].prototype;
        const auto duplicate = std::find_if(
            prototypeLinks_.begin() + static_cast<std::ptrdiff_t>(prototypeStart),
            prototypeLinks_.end(), [&](const auto representative) {
              return instances_[representative].prototype == prototype;
            });
        if (duplicate == prototypeLinks_.end())
          prototypeLinks_.push_back(static_cast<std::uint32_t>(member));
      }
      tiles_[tileIndex].firstPrototype = prototypeStart;
      tiles_[tileIndex].prototypeCount = static_cast<std::uint32_t>(
          prototypeLinks_.size() - prototypeStart);
      return tileIndex;
    }

    const Vec3 center = tile.center;
    std::vector<std::size_t> sorted(members.begin(), members.end());
    std::stable_sort(sorted.begin(), sorted.end(), [&](const auto left,
                                                       const auto right) {
      const auto &a = instances_[left].position;
      const auto &b = instances_[right].position;
      const int aSide = (a.x >= center.x ? 1 : 0) | (a.z >= center.z ? 2 : 0);
      const int bSide = (b.x >= center.x ? 1 : 0) | (b.z >= center.z ? 2 : 0);
      return aSide == bSide ? left < right : aSide < bSide;
    });

    const std::size_t childStart = childLinks_.size();
    const std::size_t quarter = (sorted.size() + 3) / 4;
    std::uint16_t childCount = 0;
    childLinks_.resize(childLinks_.size() +
                       (sorted.size() + quarter - 1) / quarter);
    for (std::size_t begin = 0; begin < sorted.size(); begin += quarter) {
      const auto end = std::min(begin + quarter, sorted.size());
      const auto childIndex = self(
          self, std::span<const std::size_t>(sorted).subspan(begin, end - begin),
          depth + 1);
      childLinks_[childStart + childCount] = childIndex;
      ++childCount;
    }
    tiles_[tileIndex].firstChild = static_cast<std::uint32_t>(childStart);
    tiles_[tileIndex].childCount = childCount;
    const auto prototypeStart = prototypeLinks_.size();
    for (std::uint16_t child = 0; child < childCount; ++child) {
      const auto &childTile = tiles_[childLinks_[childStart + child]];
      for (const auto representative :
           std::span<const std::uint32_t>(prototypeLinks_)
               .subspan(childTile.firstPrototype, childTile.prototypeCount)) {
        const auto prototype = instances_[representative].prototype;
        const auto duplicate = std::find_if(
            prototypeLinks_.begin() + static_cast<std::ptrdiff_t>(prototypeStart),
            prototypeLinks_.end(), [&](const auto existing) {
              return instances_[existing].prototype == prototype;
            });
        if (duplicate == prototypeLinks_.end())
          prototypeLinks_.push_back(representative);
      }
    }
    tiles_[tileIndex].firstPrototype = prototypeStart;
    tiles_[tileIndex].prototypeCount = static_cast<std::uint32_t>(
        prototypeLinks_.size() - prototypeStart);
    return tileIndex;
  };
  build(build, indices, 0);
}

void TerrainFoliageHierarchy::rebuildProceduralGrid(
    Vec3 minimum, Vec3 maximum, std::uint64_t instanceCount,
    std::uint32_t prototype, float instanceRadius, float tileSize) {
  instances_.clear();
  tiles_.clear();
  childLinks_.clear();
  instanceLinks_.clear();
  prototypeLinks_.clear();
  if (instanceCount == 0 || tileSize <= 0.0F)
    return;

  const auto columns = static_cast<std::uint32_t>(std::max(
      1.0F, std::ceil((maximum.x - minimum.x) / tileSize)));
  const auto rows = static_cast<std::uint32_t>(std::max(
      1.0F, std::ceil((maximum.z - minimum.z) / tileSize)));
  const auto tileCount = static_cast<std::uint64_t>(columns) * rows;
  const auto countPerTile = [&](std::uint64_t index) {
    const auto base = instanceCount / tileCount;
    return base + (index < instanceCount % tileCount ? 1U : 0U);
  };

  TerrainFoliageTile root;
  root.center = {(minimum.x + maximum.x) * 0.5F,
                 (minimum.y + maximum.y) * 0.5F,
                 (minimum.z + maximum.z) * 0.5F};
  root.radius = std::sqrt(distanceSquared(root.center, maximum));
  root.firstChild = 0;
  root.childCount = static_cast<std::uint16_t>(
      std::min<std::uint64_t>(tileCount, std::numeric_limits<std::uint16_t>::max()));
  root.procedural = true;
  root.virtualInstanceCount = instanceCount;
  tiles_.push_back(root);
  childLinks_.reserve(static_cast<std::size_t>(tileCount));
  instances_.reserve(static_cast<std::size_t>(std::min<std::uint64_t>(tileCount, 1'000'000)));
  prototypeLinks_.reserve(instances_.capacity());

  const auto limitedTiles = static_cast<std::uint64_t>(root.childCount);
  for (std::uint64_t index = 0; index < limitedTiles; ++index) {
    const auto x = static_cast<std::uint32_t>(index % columns);
    const auto z = static_cast<std::uint32_t>(index / columns);
    const Vec3 center{minimum.x + (static_cast<float>(x) + 0.5F) * tileSize,
                      minimum.y,
                      minimum.z + (static_cast<float>(z) + 0.5F) * tileSize};
    const auto representative = static_cast<std::uint32_t>(instances_.size());
    instances_.push_back({center, instanceRadius, prototype});
    prototypeLinks_.push_back(representative);
    TerrainFoliageTile tile;
    tile.center = center;
    tile.radius = std::sqrt(2.0F) * tileSize * 0.5F + instanceRadius;
    tile.firstPrototype = static_cast<std::size_t>(index);
    tile.prototypeCount = 1;
    tile.virtualInstanceCount = countPerTile(index);
    tile.procedural = true;
    childLinks_.push_back(static_cast<std::uint32_t>(tiles_.size()));
    tiles_.push_back(tile);
  }
  tiles_[0].childCount = static_cast<std::uint16_t>(childLinks_.size());
  // The first child representative is also a stable prototype representative
  // for the root aggregate draw.
  tiles_[0].firstPrototype = 0;
  tiles_[0].prototypeCount = childLinks_.empty() ? 0U : 1U;
}

std::span<const std::uint32_t> TerrainFoliageHierarchy::tileInstanceIndices(
    const TerrainFoliageTile &tile) const noexcept {
  return std::span<const std::uint32_t>(instanceLinks_)
      .subspan(tile.firstInstance, tile.instanceCount);
}

std::span<const std::uint32_t>
TerrainFoliageHierarchy::tilePrototypeIndices(const TerrainFoliageTile &tile) const
    noexcept {
  return std::span<const std::uint32_t>(prototypeLinks_)
      .subspan(tile.firstPrototype, tile.prototypeCount);
}

std::vector<TerrainFoliageVisibleTile>
TerrainFoliageHierarchy::select(Vec3 camera, float viewDistance) const {
  std::vector<TerrainFoliageVisibleTile> result;
  if (tiles_.empty())
    return result;
  const float maximumDistance = std::max(viewDistance, 0.0F);
  result.reserve(std::min<std::size_t>(tiles_.size(), 1024));
  const float aggregateDistance = std::min(settings_.aggregateDistance,
                                           maximumDistance);
  const auto visit = [&](auto &&self, std::uint32_t index) -> void {
    const auto &tile = tiles_[index];
    const float distanceSquaredToTile = distanceSquared(camera, tile.center);
    const float allowedDistance = maximumDistance + tile.radius;
    if (distanceSquaredToTile > allowedDistance * allowedDistance)
      return;
    const float distance = std::sqrt(distanceSquaredToTile);
    const bool useAggregate = index != 0 && !tile.isLeaf() &&
                               distance >= aggregateDistance &&
                               tile.radius <= aggregateDistance;
    if (tile.procedural && index != 0) {
      const auto representation =
          distance >= aggregateDistance
              ? TerrainFoliageRepresentation::AggregateTile
              : TerrainFoliageRepresentation::VoxelTile;
      result.push_back({index, representation});
      return;
    }
    if (tile.procedural && index == 0) {
      for (std::uint16_t child = 0; child < tile.childCount; ++child)
        self(self, childLinks_[tile.firstChild + child]);
      return;
    }
    if (tile.isLeaf() || useAggregate) {
      result.push_back({index, tile.isLeaf()
                                  ? TerrainFoliageRepresentation::IndividualInstances
                                  : TerrainFoliageRepresentation::AggregateTile});
      return;
    }
    for (std::uint16_t child = 0; child < tile.childCount; ++child)
      self(self, childLinks_[tile.firstChild + child]);
  };
  visit(visit, 0);
  return result;
}

} // namespace demi::runtime
