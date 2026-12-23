#include "demi/assets/FoliageTileAsset.h"

#include "demi/filesystem/AtomicTextFile.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <set>

namespace demi::assets::foliage_tile {
namespace {

constexpr std::uint32_t EndianMarker = 0x01020304U;
constexpr std::uint32_t Flags = 1U;
constexpr std::size_t TrailerBytes = sizeof(std::uint64_t);

template <typename Value> struct BitsType {
  using type = std::make_unsigned_t<Value>;
};
template <> struct BitsType<float> { using type = std::uint32_t; };
template <> struct BitsType<bool> { using type = std::uint8_t; };

void append(std::vector<std::byte> &output, const void *data,
             const std::size_t size) {
  const auto *bytes = static_cast<const std::byte *>(data);
  output.insert(output.end(), bytes, bytes + size);
}
template <typename Value> void appendLittle(std::vector<std::byte> &output,
                                            const Value value) {
  static_assert(std::is_integral_v<Value> || std::is_floating_point_v<Value>);
  using Unsigned = typename BitsType<Value>::type;
  Unsigned bits = 0;
  if constexpr (std::is_floating_point_v<Value>) {
    static_assert(sizeof(Value) == 4);
    bits = std::bit_cast<std::uint32_t>(value);
  } else {
    bits = static_cast<Unsigned>(value);
  }
  for (std::size_t index = 0; index < sizeof(Unsigned); ++index) {
    output.push_back(
        static_cast<std::byte>((bits >> (8U * index)) & 0xFFU));
  }
}

class Reader {
public:
  explicit Reader(std::span<const std::byte> input) : input_(input) {}
  [[nodiscard]] std::size_t remaining() const { return input_.size() - offset_; }
  [[nodiscard]] bool finished() const { return offset_ == input_.size(); }
  template <typename Value> [[nodiscard]] bool read(Value &value) {
    using Unsigned = typename BitsType<Value>::type;
    if (remaining() < sizeof(Unsigned))
      return false;
    Unsigned bits = 0;
    for (std::size_t index = 0; index < sizeof(Unsigned); ++index) {
      bits |= static_cast<Unsigned>(
                  std::to_integer<unsigned>(input_[offset_ + index]))
              << (8U * index);
    }
    offset_ += sizeof(Unsigned);
    if constexpr (std::is_floating_point_v<Value>) {
      value = std::bit_cast<Value>(bits);
    } else {
      value = static_cast<Value>(bits);
    }
    return true;
  }
  [[nodiscard]] bool skip(const std::size_t count) {
    if (remaining() < count)
      return false;
    offset_ += count;
    return true;
  }
  [[nodiscard]] std::span<const std::byte> take(const std::size_t count) {
    if (remaining() < count)
      return {};
    const auto result = input_.subspan(offset_, count);
    offset_ += count;
    return result;
  }

private:
  std::span<const std::byte> input_;
  std::size_t offset_ = 0;
};

std::uint64_t fnv1a64(const std::span<const std::byte> bytes) {
  std::uint64_t hash = 14695981039346656037ULL;
  for (const auto byte : bytes) {
    hash ^= std::to_integer<unsigned char>(byte);
    hash *= 1099511628211ULL;
  }
  return hash;
}

bool finite(const Vec3 &value) {
  return std::isfinite(value.x) && std::isfinite(value.y) &&
         std::isfinite(value.z);
}

bool validUtf8(const std::string &value) {
  std::size_t index = 0;
  while (index < value.size()) {
    const auto byte = static_cast<unsigned char>(value[index]);
    std::size_t count = 0;
    if (byte < 0x80)
      count = 1;
    else if ((byte & 0xE0) == 0xC0)
      count = 2;
    else if ((byte & 0xF0) == 0xE0)
      count = 3;
    else if ((byte & 0xF8) == 0xF0)
      count = 4;
    else
      return false;
    if (index + count > value.size())
      return false;
    for (std::size_t offset = 1; offset < count; ++offset) {
      if ((static_cast<unsigned char>(value[index + offset]) & 0xC0) != 0x80)
        return false;
    }
    index += count;
  }
  return true;
}

bool validTileSize(const std::uint32_t value) {
  return value >= 1 && value <= 65536 && (value & (value - 1)) == 0;
}

bool fail(std::string &error, const char *message) {
  error = message;
  return false;
}

} // namespace

bool validate(const TileAsset &tile, std::string &error) {
  if (!validTileSize(tile.tileSize))
    return fail(error, "Foliage tile size must be a power of two in [1, 65536]");
  if (tile.leafResolution == 0 || tile.leafResolution > 64 ||
      tile.aggregateResolution == 0 || tile.aggregateResolution > 64)
    return fail(error, "Foliage tile resolutions must be in [1, 64]");
  if (tile.models.empty())
    return fail(error, "Foliage tile requires at least one model");
  std::string previousId;
  std::uint64_t placementSum = 0;
  for (std::size_t index = 0; index < tile.models.size(); ++index) {
    const auto &model = tile.models[index];
    if (model.assetId.empty() || !validUtf8(model.assetId))
      return fail(error, "Foliage tile model asset ID must be non-empty UTF-8");
    if (!model.contentHash.empty() && !validUtf8(model.contentHash))
      return fail(error, "Foliage tile model content hash must be UTF-8");
    if (index > 0 && !(previousId < model.assetId))
      return fail(error, "Foliage tile model IDs must be sorted and unique");
    previousId = model.assetId;
    if (!finite(model.meshSize) || model.meshSize.x <= 0 ||
        model.meshSize.y <= 0 || model.meshSize.z <= 0)
      return fail(error, "Foliage tile model mesh size must be positive");
    if (!std::ranges::all_of(model.baseTint, [](const float channel) {
          return std::isfinite(channel) && channel >= 0.0F && channel <= 1.0F;
        }))
      return fail(error, "Foliage tile model tint must be finite in [0, 1]");
    if (!std::isfinite(model.roughness) || model.roughness < 0.0F)
      return fail(error, "Foliage tile model roughness must be finite and nonnegative");
    if (model.prototypeResolution == 0 || model.prototypeResolution > 64)
      return fail(error, "Foliage tile model resolution must be in [1, 64]");
    placementSum += model.placementCount;
  }
  if (placementSum != 0 && placementSum != tile.instances.size())
    return fail(error, "Foliage tile model placement counts do not sum to instance count");
  if (tile.instances.empty())
    return fail(error, "Foliage tile requires at least one instance");
  for (const auto &instance : tile.instances) {
    if (instance.model >= tile.models.size())
      return fail(error, "Foliage tile instance references an unknown model");
    if (!finite(instance.position) || !finite(instance.rotation) ||
        !finite(instance.scale) || instance.scale.x <= 0 ||
        instance.scale.y <= 0 || instance.scale.z <= 0)
      return fail(error, "Foliage tile instance transform must be finite with positive scale");
  }
  if (tile.order.size() != tile.instances.size())
    return fail(error, "Foliage tile order must contain every instance");
  std::vector<bool> seen(tile.instances.size(), false);
  for (const auto index : tile.order) {
    if (index >= tile.instances.size() || seen[index])
      return fail(error, "Foliage tile order must be a permutation of instances");
    seen[index] = true;
  }
  if (tile.nodes.empty())
    return fail(error, "Foliage tile requires a hierarchy root");
  if (tile.nodes.front().count != tile.instances.size())
    return fail(error, "Foliage tile root must cover every instance");
  std::vector<bool> visited(tile.nodes.size(), false);
  const auto visit = [&](auto &&self, const std::size_t index,
                          std::vector<bool> &path) -> bool {
    if (index >= tile.nodes.size())
      return fail(error, "Foliage tile hierarchy references an invalid node");
    if (path[index])
      return fail(error, "Foliage tile hierarchy contains a cycle");
    if (visited[index])
      return true;
    const auto &node = tile.nodes[index];
    if (!finite(node.boundsMin) || !finite(node.boundsMax) ||
        node.boundsMin.x > node.boundsMax.x || node.boundsMin.y > node.boundsMax.y ||
        node.boundsMin.z > node.boundsMax.z)
      return fail(error, "Foliage tile node bounds are invalid");
    if (!std::isfinite(node.geometricError) || node.geometricError < 0.0F)
      return fail(error, "Foliage tile node error must be finite and nonnegative");
    if (node.count == 0 || node.first > tile.instances.size() ||
        node.count > tile.instances.size() - node.first)
      return fail(error, "Foliage tile node placement range is invalid");
    if (node.volumeKind == 0) {
      if (node.sharedModel >= tile.models.size())
        return fail(error, "Foliage tile node shared model is invalid");
    } else if (node.volumeKind == 1) {
      if (node.cellCount == 0 || node.firstCell > tile.cells.size() ||
          node.cellCount > tile.cells.size() - node.firstCell)
        return fail(error, "Foliage tile node cell range is invalid");
      if (!std::isfinite(node.cellSize) || node.cellSize <= 0.0F)
        return fail(error, "Foliage tile node cell size must be positive");
      std::uint64_t product = 1;
      for (const auto dimension : node.dimensions) {
        if (dimension == 0 || dimension > 64)
          return fail(error, "Foliage tile node dimensions must be in [1, 64]");
        product *= dimension;
      }
      if (product != node.cellCount)
        return fail(error, "Foliage tile node dimensions do not match cell count");
    } else {
      return fail(error, "Foliage tile node volume kind is unknown");
    }
    path[index] = true;
    if (!node.leaf) {
      if (node.left < 0 || node.right < 0)
        return fail(error, "Foliage tile internal node is missing children");
      if (node.left >= static_cast<std::int32_t>(tile.nodes.size()) ||
          node.right >= static_cast<std::int32_t>(tile.nodes.size()))
        return fail(error, "Foliage tile child index is out of range");
      if (tile.nodes[static_cast<std::size_t>(node.left)].count +
              tile.nodes[static_cast<std::size_t>(node.right)].count !=
          node.count)
        return fail(error, "Foliage tile child placement counts do not match parent");
      if (!self(self, static_cast<std::size_t>(node.left), path) ||
          !self(self, static_cast<std::size_t>(node.right), path))
        return false;
    }
    path[index] = false;
    visited[index] = true;
    return true;
  };
  std::vector<bool> path(tile.nodes.size(), false);
  if (!visit(visit, 0, path))
    return false;
  for (const bool value : visited)
    if (!value)
      return fail(error, "Foliage tile hierarchy has unreachable nodes");
  for (const auto cell : tile.cells) {
    const auto alpha = (cell >> 24U) & 0xFFU;
    if (alpha != 0U && alpha != 0xFFU)
      return fail(error, "Foliage tile cells must be empty or fully occupied");
    if (cell == 0U && alpha != 0U)
      return fail(error, "Foliage tile empty cell must be zero");
  }
  error.clear();
  return true;
}

std::vector<std::byte> encode(const TileAsset &tile, std::string &error) {
  if (!validate(tile, error))
    return {};
  std::vector<std::byte> payload;
  // Section A: model table.
  for (const auto &model : tile.models) {
    appendLittle(payload, static_cast<std::uint32_t>(model.assetId.size()));
    append(payload, model.assetId.data(), model.assetId.size());
    appendLittle(payload, static_cast<std::uint32_t>(model.contentHash.size()));
    append(payload, model.contentHash.data(), model.contentHash.size());
    for (const float value :
         {model.meshSize.x, model.meshSize.y, model.meshSize.z})
      appendLittle(payload, value);
    for (const float channel : model.baseTint)
      appendLittle(payload, channel);
    appendLittle(payload, model.roughness);
    appendLittle(payload, model.prototypeResolution);
    appendLittle(payload, model.placementCount);
  }
  // Section B: instances (model, position, rotation, scale).
  for (const auto &instance : tile.instances) {
    appendLittle(payload, instance.model);
    for (const float value :
         {instance.position.x, instance.position.y, instance.position.z,
          instance.rotation.x, instance.rotation.y, instance.rotation.z,
          instance.scale.x, instance.scale.y, instance.scale.z})
      appendLittle(payload, value);
  }
  // Section C: order permutation.
  for (const auto index : tile.order)
    appendLittle(payload, index);
  // Section D: node table.
  for (const auto &node : tile.nodes) {
    for (const float value :
         {node.boundsMin.x, node.boundsMin.y, node.boundsMin.z,
          node.boundsMax.x, node.boundsMax.y, node.boundsMax.z})
      appendLittle(payload, value);
    appendLittle(payload, node.geometricError);
    appendLittle(payload, node.first);
    appendLittle(payload, node.count);
    appendLittle(payload, node.left);
    appendLittle(payload, node.right);
    appendLittle(payload, static_cast<std::uint8_t>(node.leaf ? 1U : 0U));
    appendLittle(payload, node.volumeKind);
    appendLittle(payload, node.sharedModel);
    appendLittle(payload, node.firstCell);
    appendLittle(payload, node.cellCount);
    for (const auto dimension : node.dimensions)
      appendLittle(payload, dimension);
    appendLittle(payload, node.cellSize);
  }
  // Section E: cell table.
  for (const auto cell : tile.cells)
    appendLittle(payload, cell);

  std::vector<std::byte> output;
  output.reserve(HeaderBytes + payload.size() + TrailerBytes);
  append(output, Magic.data(), Magic.size());
  appendLittle(output, EndianMarker);
  appendLittle(output, FormatVersion);
  appendLittle(output, HeaderBytes);
  appendLittle(output, Flags);
  appendLittle(output, 1.0F);
  appendLittle(output, tile.tileSize);
  appendLittle(output, tile.tileX);
  appendLittle(output, tile.tileY);
  appendLittle(output, tile.tileZ);
  appendLittle(output, static_cast<std::uint32_t>(tile.models.size()));
  appendLittle(output, static_cast<std::uint32_t>(tile.instances.size()));
  appendLittle(output, static_cast<std::uint32_t>(tile.nodes.size()));
  appendLittle(output, static_cast<std::uint32_t>(tile.cells.size()));
  appendLittle(output, static_cast<std::uint64_t>(payload.size()));
  appendLittle(output, tile.leafResolution);
  appendLittle(output, tile.aggregateResolution);
  appendLittle(output, tile.membershipDigest);
  output.insert(output.end(), payload.begin(), payload.end());
  appendLittle(output, fnv1a64(output));
  error.clear();
  return output;
}

bool decode(const std::span<const std::byte> bytes, TileAsset &tile,
             std::string &error) {
  if (bytes.size() < HeaderBytes + TrailerBytes)
    return fail(error, "Foliage tile payload is truncated");
  Reader header(bytes.first(HeaderBytes));
  std::array<char, 8> magic{};
  for (char &entry : magic) {
    std::byte value{};
    if (!header.read(value))
      return fail(error, "Foliage tile header is truncated");
    entry = static_cast<char>(std::to_integer<unsigned>(value));
  }
  if (magic != Magic)
    return fail(error, "Foliage tile has an unknown format");
  std::uint32_t marker = 0, version = 0, headerBytes = 0, flags = 0;
  float probe = 0.0F;
  TileAsset candidate;
  std::uint32_t modelCount = 0, instanceCount = 0, nodeCount = 0,
              cellCount = 0;
  std::uint64_t payloadBytes = 0;
  if (!header.read(marker) || !header.read(version) ||
      !header.read(headerBytes) || !header.read(flags) ||
      !header.read(probe) || !header.read(candidate.tileSize) ||
      !header.read(candidate.tileX) || !header.read(candidate.tileY) ||
      !header.read(candidate.tileZ) || !header.read(modelCount) ||
      !header.read(instanceCount) || !header.read(nodeCount) ||
      !header.read(cellCount) || !header.read(payloadBytes) ||
      !header.read(candidate.leafResolution) ||
      !header.read(candidate.aggregateResolution) ||
      !header.read(candidate.membershipDigest))
    return fail(error, "Foliage tile header is truncated");
  if (marker != EndianMarker)
    return fail(error, "Foliage tile endian marker is invalid");
  if (version != FormatVersion)
    return fail(error, "Foliage tile version is unsupported");
  if (headerBytes != HeaderBytes)
    return fail(error, "Foliage tile header size is invalid");
  if (flags != Flags)
    return fail(error, "Foliage tile flags are unsupported");
  if (probe != 1.0F)
    return fail(error, "Foliage tile float probe is invalid");
  if (bytes.size() - HeaderBytes - TrailerBytes != payloadBytes)
    return fail(error, "Foliage tile payload length is invalid");
  const std::size_t payloadSize = static_cast<std::size_t>(payloadBytes);
  Reader reader(bytes.subspan(HeaderBytes, payloadSize));
  const auto readString = [&](std::string &value) -> bool {
    std::uint32_t length = 0;
    if (!reader.read(length) || length > 4096 || reader.remaining() < length)
      return false;
    const auto stringBytes = reader.take(length);
    value.assign(reinterpret_cast<const char *>(stringBytes.data()), length);
    return true;
  };
  // Section A.
  if (modelCount == 0)
    return fail(error, "Foliage tile requires at least one model");
  if (payloadSize / 56 < modelCount)
    return fail(error, "Foliage tile model table exceeds payload");
  candidate.models.reserve(modelCount);
  for (std::uint32_t index = 0; index < modelCount; ++index) {
    ModelAsset model;
    if (!readString(model.assetId) || !readString(model.contentHash))
      return fail(error, "Foliage tile model table is truncated");
    if (!reader.read(model.meshSize.x) || !reader.read(model.meshSize.y) ||
        !reader.read(model.meshSize.z))
      return fail(error, "Foliage tile model size is truncated");
    for (float &channel : model.baseTint)
      if (!reader.read(channel))
        return fail(error, "Foliage tile model tint is truncated");
    if (!reader.read(model.roughness) ||
        !reader.read(model.prototypeResolution) ||
        !reader.read(model.placementCount))
      return fail(error, "Foliage tile model metadata is truncated");
    candidate.models.push_back(std::move(model));
  }
  // Section B.
  if (instanceCount == 0 || reader.remaining() / 40 < instanceCount)
    return fail(error, "Foliage tile instance table exceeds payload");
  candidate.instances.reserve(instanceCount);
  for (std::uint32_t index = 0; index < instanceCount; ++index) {
    InstanceAsset instance;
    if (!reader.read(instance.model) || !reader.read(instance.position.x) ||
        !reader.read(instance.position.y) || !reader.read(instance.position.z) ||
        !reader.read(instance.rotation.x) || !reader.read(instance.rotation.y) ||
        !reader.read(instance.rotation.z) || !reader.read(instance.scale.x) ||
        !reader.read(instance.scale.y) || !reader.read(instance.scale.z))
      return fail(error, "Foliage tile instance table is truncated");
    candidate.instances.push_back(instance);
  }
  // Section C.
  if (reader.remaining() / 4 < instanceCount)
    return fail(error, "Foliage tile order table exceeds payload");
  candidate.order.reserve(instanceCount);
  for (std::uint32_t index = 0; index < instanceCount; ++index) {
    std::uint32_t value = 0;
    if (!reader.read(value))
      return fail(error, "Foliage tile order table is truncated");
    candidate.order.push_back(value);
  }
  // Section D.
  if (nodeCount == 0 || reader.remaining() / 72 < nodeCount)
    return fail(error, "Foliage tile node table exceeds payload");
  candidate.nodes.reserve(nodeCount);
  for (std::uint32_t index = 0; index < nodeCount; ++index) {
    NodeAsset node;
    if (!reader.read(node.boundsMin.x) || !reader.read(node.boundsMin.y) ||
        !reader.read(node.boundsMin.z) || !reader.read(node.boundsMax.x) ||
        !reader.read(node.boundsMax.y) || !reader.read(node.boundsMax.z) ||
        !reader.read(node.geometricError) || !reader.read(node.first) ||
        !reader.read(node.count) || !reader.read(node.left) ||
        !reader.read(node.right))
      return fail(error, "Foliage tile node table is truncated");
    std::uint8_t leaf = 0;
    if (!reader.read(leaf) || !reader.read(node.volumeKind) ||
        !reader.read(node.sharedModel) || !reader.read(node.firstCell) ||
        !reader.read(node.cellCount))
      return fail(error, "Foliage tile node metadata is truncated");
    if (leaf > 1)
      return fail(error, "Foliage tile node leaf flag is invalid");
    node.leaf = leaf != 0;
    for (std::uint32_t &dimension : node.dimensions)
      if (!reader.read(dimension))
        return fail(error, "Foliage tile node dimensions are truncated");
    if (!reader.read(node.cellSize))
      return fail(error, "Foliage tile node cell size is truncated");
    candidate.nodes.push_back(node);
  }
  // Section E.
  if (reader.remaining() / 4 < cellCount)
    return fail(error, "Foliage tile cell table exceeds payload");
  candidate.cells.reserve(cellCount);
  for (std::uint32_t index = 0; index < cellCount; ++index) {
    std::uint32_t cell = 0;
    if (!reader.read(cell))
      return fail(error, "Foliage tile cell table is truncated");
    candidate.cells.push_back(cell);
  }
  if (!reader.finished())
    return fail(error, "Foliage tile has trailing payload bytes");
  if (!validate(candidate, error))
    return false;
  Reader trailer(bytes.subspan(HeaderBytes + payloadSize));
  std::uint64_t digest = 0;
  if (!trailer.read(digest))
    return fail(error, "Foliage tile digest is truncated");
  if (digest != fnv1a64(bytes.first(HeaderBytes + payloadSize)))
    return fail(error, "Foliage tile checksum does not match");
  candidate.contentHash = digest;
  tile = std::move(candidate);
  error.clear();
  return true;
}

std::optional<std::vector<std::byte>>
readFile(const std::filesystem::path &path, std::string &error) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    error = "Could not open foliage tile: " + path.string();
    return std::nullopt;
  }
  input.seekg(0, std::ios::end);
  const auto size = input.tellg();
  if (size < 0) {
    error = "Could not determine foliage tile size: " + path.string();
    return std::nullopt;
  }
  input.seekg(0, std::ios::beg);
  std::vector<std::byte> bytes(static_cast<std::size_t>(size));
  if (size > 0 && !input.read(reinterpret_cast<char *>(bytes.data()), size)) {
    error = "Could not read foliage tile: " + path.string();
    return std::nullopt;
  }
  error.clear();
  return bytes;
}

bool writeFileAtomically(const std::filesystem::path &path,
                          const std::span<const std::byte> bytes,
                          std::string &error) {
  std::error_code code;
  if (!atomicWriteText(
          path,
          std::string_view(reinterpret_cast<const char *>(bytes.data()),
                            bytes.size()),
          code)) {
    error = "Could not write foliage tile " + path.string() + ": " +
            code.message();
    return false;
  }
  error.clear();
  return true;
}

} // namespace demi::assets::foliage_tile
