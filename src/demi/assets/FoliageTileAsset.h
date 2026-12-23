#pragma once

#include "demi/runtime/scene/model/SceneTypes.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace demi::assets::foliage_tile {

using demi::runtime::Vec3;

inline constexpr std::uint32_t FormatVersion = 1;
inline constexpr std::array<char, 8> Magic{'D', 'M', 'F', 'G', 'T', 'I', 'L', '1'};
inline constexpr std::uint32_t HeaderBytes = 96;
inline constexpr std::uint32_t InvalidModel = 0xFFFFFFFFU;

// One model participating in a world-space forest tile.
struct ModelAsset {
  std::string assetId;
  std::string contentHash;
  Vec3 meshSize{1.0F, 1.0F, 1.0F};
  std::array<float, 4> baseTint{1.0F, 1.0F, 1.0F, 1.0F};
  float roughness = 0.8F;
  std::uint32_t prototypeResolution = 32;
  std::uint32_t placementCount = 0;
};

// Tile-local placement. Scale components must be positive and finite.
struct InstanceAsset {
  std::uint32_t model = 0;
  Vec3 position{};
  Vec3 rotation{};
  Vec3 scale{1.0F, 1.0F, 1.0F};
};

// One spatial aggregation node. Bounds and cell data are tile-local.
struct NodeAsset {
  Vec3 boundsMin{};
  Vec3 boundsMax{};
  float geometricError = 0.0F;
  std::uint32_t first = 0;
  std::uint32_t count = 0;
  std::int32_t left = -1;
  std::int32_t right = -1;
  bool leaf = true;
  // 0 = shared model prototype, 1 = embedded cell table.
  std::uint8_t volumeKind = 0;
  std::uint16_t sharedModel = 0;
  std::uint32_t firstCell = 0;
  std::uint32_t cellCount = 0;
  std::array<std::uint32_t, 3> dimensions{};
  float cellSize = 0.0F;
};

// Complete, self-contained forest tile payload.
struct TileAsset {
  std::uint32_t tileSize = 64;
  std::int64_t tileX = 0;
  std::int64_t tileY = 0;
  std::int64_t tileZ = 0;
  std::uint32_t leafResolution = 32;
  std::uint32_t aggregateResolution = 16;
  std::uint64_t membershipDigest = 0;
  std::vector<ModelAsset> models;
  std::vector<InstanceAsset> instances;
  std::vector<std::uint32_t> order;
  std::vector<NodeAsset> nodes;
  std::vector<std::uint32_t> cells;
  // Filled by decode(): verified trailer digest.
  std::uint64_t contentHash = 0;
};

[[nodiscard]] bool validate(const TileAsset &tile, std::string &error);

// Serializes the tile with an explicit little-endian header, payload sections
// and a trailing FNV-1a 64-bit digest.
[[nodiscard]] std::vector<std::byte> encode(const TileAsset &tile,
                                             std::string &error);

// Validates structure and digest completely before assigning `tile`.
[[nodiscard]] bool decode(std::span<const std::byte> bytes, TileAsset &tile,
                           std::string &error);

[[nodiscard]] std::optional<std::vector<std::byte>>
readFile(const std::filesystem::path &path, std::string &error);
[[nodiscard]] bool writeFileAtomically(const std::filesystem::path &path,
                                        std::span<const std::byte> bytes,
                                        std::string &error);

} // namespace demi::assets::foliage_tile
