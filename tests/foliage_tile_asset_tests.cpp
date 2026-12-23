#include "demi/assets/FoliageTileAsset.h"

#include <cassert>
#include <filesystem>
#include <iostream>

using namespace demi;
using namespace demi::assets::foliage_tile;

namespace {

TileAsset validTile() {
  TileAsset tile;
  tile.tileSize = 64;
  tile.tileX = -3;
  tile.tileY = 1;
  tile.tileZ = 7;
  tile.leafResolution = 32;
  tile.aggregateResolution = 16;
  tile.membershipDigest = 0x123456789ABCDEF0ULL;
  tile.models = {
      {.assetId = "asset://terrain/alpine/tree_island",
       .contentHash = "fnv1a64:1111111111111111",
       .meshSize = {1.0F, 1.0F, 1.0F},
       .baseTint = {0.25F, 0.5F, 0.75F, 1.0F},
       .roughness = 0.8F,
       .prototypeResolution = 32,
       .placementCount = 1},
      {.assetId = "asset://terrain/alpine/tree_near",
       .contentHash = "fnv1a64:2222222222222222",
       .meshSize = {1.0F, 1.0F, 1.0F},
       .baseTint = {1.0F, 1.0F, 1.0F, 1.0F},
       .roughness = 0.7F,
       .prototypeResolution = 32,
       .placementCount = 1},
  };
  tile.instances = {
      {.model = 0, .position = {3.0F, 4.0F, 5.0F}, .rotation = {0.0F, 0.25F, 0.0F}},
      {.model = 1, .position = {-6.0F, 1.0F, 2.0F}, .rotation = {0.0F, -0.5F, 0.0F}},
  };
  tile.order = {1, 0};
  tile.nodes = {
      {.boundsMin = {-6.0F, 1.0F, 2.0F},
       .boundsMax = {3.0F, 4.0F, 5.0F},
       .geometricError = 3.5F,
       .first = 0,
       .count = 2,
       .left = 1,
       .right = 2,
       .leaf = false,
       .volumeKind = 0,
       .sharedModel = 0},
      {.boundsMin = {3.0F, 4.0F, 5.0F},
       .boundsMax = {4.0F, 5.0F, 6.0F},
       .geometricError = 1.0F,
       .first = 0,
       .count = 1,
       .leaf = true,
       .volumeKind = 0,
       .sharedModel = 0},
      {.boundsMin = {-6.0F, 1.0F, 2.0F},
       .boundsMax = {-4.0F, 3.0F, 3.0F},
       .geometricError = 0.5F,
       .first = 1,
       .count = 1,
       .leaf = true,
       .volumeKind = 1,
       .firstCell = 0,
       .cellCount = 2,
       .dimensions = {2, 1, 1},
       .cellSize = 1.0F},
  };
  tile.cells = {0xff00ff00U, 0U};
  return tile;
}

void roundTrip() {
  const TileAsset source = validTile();
  std::string error;
  if (!validate(source, error))
    std::cerr << "valid tile rejected: " << error << "\n";
  assert(validate(source, error));
  const auto first = encode(source, error);
  assert(!first.empty());
  const auto second = encode(source, error);
  assert(first == second);
  TileAsset decoded;
  assert(decode(first, decoded, error));
  assert(decoded.tileSize == 64);
  assert(decoded.tileX == -3 && decoded.tileY == 1 && decoded.tileZ == 7);
  assert(decoded.leafResolution == 32 && decoded.aggregateResolution == 16);
  assert(decoded.membershipDigest == 0x123456789ABCDEF0ULL);
  assert(decoded.models.size() == 2);
  assert(decoded.models[0].assetId == "asset://terrain/alpine/tree_island");
  assert(decoded.models[0].contentHash == "fnv1a64:1111111111111111");
  assert(decoded.models[0].baseTint[2] == 0.75F);
  assert(decoded.instances.size() == 2);
  assert(decoded.instances[1].model == 1);
  assert(decoded.instances[1].position.x == -6.0F);
  assert(decoded.order == std::vector<std::uint32_t>({1, 0}));
  assert(decoded.nodes.size() == 3);
  assert(decoded.nodes[0].left == 1 && decoded.nodes[0].right == 2);
  assert(!decoded.nodes[0].leaf && decoded.nodes[2].leaf);
  assert(decoded.nodes[2].volumeKind == 1);
  assert(decoded.nodes[2].dimensions[0] == 2);
  assert(decoded.cells == std::vector<std::uint32_t>({0xff00ff00U, 0U}));
  assert(decoded.contentHash != 0);
  const auto reencoded = encode(decoded, error);
  assert(reencoded == first);
}

void rejectsInvalidLayouts() {
  std::string error;
  TileAsset tile = validTile();
  tile.tileSize = 50;
  assert(!validate(tile, error) && encode(tile, error).empty());
  tile = validTile();
  tile.models[1].assetId = tile.models[0].assetId;
  assert(!validate(tile, error));
  tile = validTile();
  tile.models.clear();
  assert(!validate(tile, error));
  tile = validTile();
  tile.instances[0].model = 9;
  assert(!validate(tile, error));
  tile = validTile();
  tile.order = {0, 0};
  assert(!validate(tile, error));
  tile = validTile();
  tile.nodes[2].dimensions = {3, 1, 1};
  assert(!validate(tile, error));
  tile = validTile();
  tile.nodes[1].count = 2;
  assert(!validate(tile, error));
  tile = validTile();
  tile.cells[1] = 0x80000000U;
  assert(!validate(tile, error));
  tile = validTile();
  tile.models[0].meshSize.x = 0.0F;
  assert(!validate(tile, error));
  tile = validTile();
  tile.models[0].assetId = "\xFF\xFE";
  assert(!validate(tile, error));
}

void rejectsCorruptionAndLeavesOutputUntouched() {
  const TileAsset source = validTile();
  std::string error;
  const auto encoded = encode(source, error);
  assert(!encoded.empty());
  TileAsset output = validTile();
  output.tileX = 999;
  auto corrupt = encoded;
  corrupt[0] ^= std::byte{0x01};
  assert(!decode(corrupt, output, error));
  assert(output.tileX == 999);
  corrupt = encoded;
  corrupt.back() ^= std::byte{0x01};
  assert(!decode(corrupt, output, error));
  assert(output.tileX == 999);
  assert(!decode(std::span<const std::byte>(encoded).first(encoded.size() - 1),
                 output, error));
  auto trailing = encoded;
  trailing.push_back(std::byte{0x00});
  assert(!decode(trailing, output, error));
  auto truncated = encoded;
  truncated.resize(HeaderBytes + 3);
  assert(!decode(truncated, output, error));
}

void fileRoundTrip() {
  const auto path =
      std::filesystem::temp_directory_path() / "demi_foliage_tile_asset_test.bin";
  std::string error;
  const auto encoded = encode(validTile(), error);
  assert(!encoded.empty());
  assert(writeFileAtomically(path, encoded, error));
  const auto read = readFile(path, error);
  assert(read.has_value() && *read == encoded);
  TileAsset decoded;
  assert(decode(*read, decoded, error));
  assert(decoded.tileSize == 64);
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

} // namespace

int main() {
  roundTrip();
  rejectsInvalidLayouts();
  rejectsCorruptionAndLeavesOutputUntouched();
  fileRoundTrip();
  std::cout << "Foliage tile asset codec tests passed\n";
  return 0;
}
