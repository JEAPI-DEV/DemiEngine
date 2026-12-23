#include "demi/runtime/render/bgfx2d/TilemapCanvasRenderer.h"

#include "demi/runtime/render/bgfx2d/ColorPacking2D.h"
#include "demi/runtime/scene/WorldQueries.h"
#include "demi/runtime/scene/components/2dcomponents/Tilemap2DComponent.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace demi::runtime::render {
namespace {

struct ResolvedTileset2D {
  const TilemapTileset2D *tileset = nullptr;
  TextureView2D texture;
  int atlasColumns = 1;
};

} // namespace

TilemapCanvasRenderer::TilemapCanvasRenderer(
    Canvas2D &canvas, TextureLibrary2D &textures,
    const std::unordered_map<std::string, TilemapAsset2D> &tilemaps)
    : canvas_(canvas), textures_(textures), tilemaps_(tilemaps) {}

bool TilemapCanvasRenderer::draw(const World &world,
                                 const Camera2DComponent &camera,
                                 const Vec2 cameraPosition,
                                 const std::uint16_t viewportWidth,
                                 const std::uint16_t viewportHeight,
                                 const float animationTime) {
  const float screenPpu =
      viewportHeight / std::max(camera.orthographicSize * 2.0F, 1.0F);
  if (screenPpu <= 0.0F) {
    return true;
  }
  const float viewHalfWidth = viewportWidth / (2.0F * screenPpu);
  const float viewHalfHeight = viewportHeight / (2.0F * screenPpu);

  for (const Entity &entity : world.entities) {
    const auto *component = entity.component<Tilemap2DComponent>();
    if (!entity.enabled || component == nullptr ||
        component->pixelsPerUnit <= 0.0F)
      continue;
    const auto assetEntry = tilemaps_.find(component->asset);
    if (assetEntry == tilemaps_.end())
      continue;
    const TilemapAsset2D &asset = assetEntry->second;
    if (asset.columns <= 0 || asset.rows <= 0)
      continue;
    const Vec2 origin = worldPosition2D(world, entity);
    const float tileWorldWidth = asset.tileWidth / component->pixelsPerUnit;
    const float tileWorldHeight = asset.tileHeight / component->pixelsPerUnit;
    if (tileWorldWidth <= 0.0F || tileWorldHeight <= 0.0F)
      continue;

    std::unordered_map<int, float> animationDurations;
    animationDurations.reserve(asset.animations.size());
    for (const auto &[sourceTile, frames] : asset.animations) {
      float duration = 0.0F;
      for (const AnimatedTileFrame2D &frame : frames)
        duration += frame.duration;
      animationDurations.emplace(sourceTile, std::max(duration, 0.001F));
    }

    for (const TilemapLayer2D &layer : asset.layers) {
      const Vec2 layerCamera{cameraPosition.x * layer.parallax,
                             cameraPosition.y * layer.parallax};
      const std::uint8_t alpha = static_cast<std::uint8_t>(
          std::lround(std::clamp(layer.opacity, 0.0F, 1.0F) * 255.0F));

      // Only prepare cells that can intersect the view. Row zero is the
      // authored top row, so its world range ends at origin.y + rows * height.
      const int firstColumn = std::clamp(
          static_cast<int>(std::floor(
              (layerCamera.x - viewHalfWidth - origin.x) / tileWorldWidth)),
          0, asset.columns - 1);
      const int lastColumn = std::clamp(
          static_cast<int>(std::floor(
              (layerCamera.x + viewHalfWidth - origin.x) / tileWorldWidth)),
          0, asset.columns - 1);
      const int firstRow = std::clamp(
          static_cast<int>(std::ceil(
              static_cast<float>(asset.rows) - 1.0F -
              (layerCamera.y + viewHalfHeight - origin.y) / tileWorldHeight)),
          0, asset.rows - 1);
      const int lastRow = std::clamp(
          static_cast<int>(std::floor(
              static_cast<float>(asset.rows) -
              (layerCamera.y - viewHalfHeight - origin.y) / tileWorldHeight)),
          0, asset.rows - 1);
      if (firstColumn > lastColumn || firstRow > lastRow)
        continue;

      // Resolve each texture once per layer; the previous code hashed the
      // texture id for every map cell.
      std::vector<ResolvedTileset2D> tilesets;
      tilesets.reserve(asset.tilesets.size());
      for (const TilemapTileset2D &tileset : asset.tilesets) {
        if (tileset.tileWidth <= 0 || tileset.tileHeight <= 0)
          continue;
        const TextureView2D texture = textures_.resolve(tileset.texture);
        if (!texture.handle)
          continue;
        tilesets.push_back(
            {.tileset = &tileset,
             .texture = texture,
             .atlasColumns = std::max(texture.width / tileset.tileWidth, 1)});
      }
      if (tilesets.empty())
        continue;
      const bool hasOverrides = !component->tileOverrides.empty();

      for (int row = firstRow; row <= lastRow; ++row) {
        for (int column = firstColumn; column <= lastColumn; ++column) {
          const std::size_t tileIndex =
              static_cast<std::size_t>(row * asset.columns + column);
          if (tileIndex >= layer.tiles.size())
            continue;
          int tile = layer.tiles[tileIndex];
          if (hasOverrides) {
            const std::string overrideKey = layer.name + "/" +
                                            std::to_string(column) + "/" +
                                            std::to_string(row);
            const auto overridden =
                component->tileOverrides.find(overrideKey);
            if (overridden != component->tileOverrides.end())
              tile = overridden->second;
          }
          if (tile <= 0)
            continue;
          if (const auto animation = asset.animations.find(tile);
              animation != asset.animations.end() &&
              !animation->second.empty()) {
            float time = std::fmod(std::max(animationTime, 0.0F),
                                    animationDurations.at(tile));
            for (const AnimatedTileFrame2D &frame : animation->second) {
              tile = frame.tile;
              time -= frame.duration;
              if (time <= 0.0F)
                break;
            }
          }
          const ResolvedTileset2D *resolved = nullptr;
          for (const ResolvedTileset2D &candidate : tilesets) {
            if (candidate.tileset->firstTile > tile)
              break;
            resolved = &candidate;
          }
          if (resolved == nullptr)
            continue;
          const TilemapTileset2D &tileset = *resolved->tileset;
          const int atlasIndex = tile - tileset.firstTile;
          if (atlasIndex < 0)
            continue;
          const TextureView2D &texture = resolved->texture;
          const float centerX =
              viewportWidth * 0.5F +
              (origin.x + (column + 0.5F) * tileWorldWidth - layerCamera.x) *
                  screenPpu;
          const float centerY =
              viewportHeight * 0.5F -
              (origin.y + (asset.rows - row - 0.5F) * tileWorldHeight -
               layerCamera.y) *
                  screenPpu;
          const float width = tileWorldWidth * screenPpu;
          const float height = tileWorldHeight * screenPpu;
          const float sourceX =
              (atlasIndex % resolved->atlasColumns) * tileset.tileWidth;
          const float sourceY =
              (atlasIndex / resolved->atlasColumns) * tileset.tileHeight;
          if (!canvas_.image(
                  texture.handle,
                  {.x = centerX - width * 0.5F,
                   .y = centerY - height * 0.5F,
                   .width = width,
                   .height = height},
                  {.u0 = sourceX / texture.width,
                   .v0 = sourceY / texture.height,
                   .u1 = (sourceX + tileset.tileWidth) / texture.width,
                   .v1 = (sourceY + tileset.tileHeight) / texture.height},
                  0x00ffffffU | (static_cast<std::uint32_t>(alpha) << 24U)))
            return false;
        }
      }
    }
  }
  return true;
}

} // namespace demi::runtime::render
