#include "demi/runtime/render/bgfx2d/IsoCanvasRenderer.h"

#include "demi/runtime/isometric/IsoGridMath.h"
#include "demi/runtime/isometric/IsoWorldQueries.h"
#include "demi/runtime/render/bgfx2d/ColorPacking2D.h"
#include "demi/runtime/render/bgfx2d/IsoSpriteVisual2D.h"
#include "demi/runtime/scene/WorldQueries.h"
#include "demi/runtime/scene/components/2dcomponents/IsoGridComponent.h"
#include "demi/runtime/scene/components/2dcomponents/IsoTransformComponent.h"
#include "demi/runtime/scene/components/2dcomponents/SpriteComponent.h"
#include "demi/runtime/scene/components/gameplay/BuildableComponent.h"

#include <algorithm>
#include <ranges>
#include <tuple>
#include <vector>

namespace demi::runtime::render {
namespace {

struct IsoProjection {
  float ppu;
  float centerX;
  float centerY;
  Vec2 camera;

  [[nodiscard]] Vec2 point(const Vec2 world) const {
    return {centerX + (world.x - camera.x) * ppu,
            centerY - (world.y - camera.y) * ppu};
  }
};

struct IsoRenderable2D {
  const Entity *entity = nullptr;
  IsoTransformComponent transform;
  const SpriteComponent *sprite = nullptr;
  const BuildableComponent *buildable = nullptr;
};

} // namespace

IsoCanvasRenderer::IsoCanvasRenderer(Canvas2D &canvas,
                                     TextureLibrary2D &textures)
    : canvas_(canvas), textures_(textures) {}

bool IsoCanvasRenderer::draw(const World &world,
                             const Camera2DComponent &camera,
                             const Vec2 cameraPosition,
                             const std::uint16_t viewportWidth,
                             const std::uint16_t viewportHeight) {
  const auto gridDefinition = isometric::gridDefinition(world);
  if (!gridDefinition)
    return true;
  const isometric::GridDefinition &grid = *gridDefinition;
  const IsoProjection projection{
      .ppu = viewportHeight / std::max(camera.orthographicSize * 2.0F, 1.0F),
      .centerX = viewportWidth * 0.5F,
      .centerY = viewportHeight * 0.5F,
      .camera = cameraPosition,
  };

  for (const Entity &entity : world.entities) {
    const auto *isoGrid = entity.component<IsoGridComponent>();
    if (!entity.enabled || isoGrid == nullptr)
      continue;
    const float halfWidth = projection.ppu * grid.cellWidth;
    const float halfHeight = projection.ppu * grid.cellHeight;
    const bool hasOverrides = !isoGrid->cellTextures.empty();
    const TextureView2D defaultTexture =
        textures_.resolve(isoGrid->defaultTexture);
    for (int depth = 0; depth < isoGrid->width + isoGrid->height - 1;
         ++depth) {
      const int firstX = std::max(0, depth - isoGrid->height + 1);
      const int lastX = std::min(isoGrid->width - 1, depth);
      for (int x = firstX; x <= lastX; ++x) {
        const int y = depth - x;
        const Vec2 worldPosition =
            isometric::tileToWorld(grid, Vec2{static_cast<float>(x),
                                                static_cast<float>(y)});
        const Vec2 center = projection.point(worldPosition);
        if (center.x + halfWidth < 0.0F ||
            center.x - halfWidth > viewportWidth ||
            center.y + halfHeight < 0.0F ||
            center.y - halfHeight > viewportHeight)
          continue;
        TextureView2D texture = defaultTexture;
        if (hasOverrides) {
          const std::string key =
              std::to_string(x) + "," + std::to_string(y);
          const auto authored = isoGrid->cellTextures.find(key);
          if (authored != isoGrid->cellTextures.end())
            texture = textures_.resolve(authored->second);
        }
        if (texture.handle) {
          const float width = halfWidth * 2.0F;
          const float height =
              width * texture.height / std::max<float>(texture.width, 1.0F);
          if (!canvas_.image(texture.handle,
                             {.x = center.x - halfWidth,
                              .y = center.y - halfHeight,
                              .width = width,
                              .height = height}))
            return false;
        }
        const Vec2 top{center.x, center.y - halfHeight};
        const Vec2 right{center.x + halfWidth, center.y};
        const Vec2 bottom{center.x, center.y + halfHeight};
        const Vec2 left{center.x - halfWidth, center.y};
        if (!canvas_.line(top.x, top.y, right.x, right.y, 1.0F, 0xbe5c7046U) ||
            !canvas_.line(right.x, right.y, bottom.x, bottom.y, 1.0F,
                          0xbe5c7046U) ||
            !canvas_.line(bottom.x, bottom.y, left.x, left.y, 1.0F,
                          0xbe5c7046U) ||
            !canvas_.line(left.x, left.y, top.x, top.y, 1.0F,
                          0xbe5c7046U))
          return false;
      }
    }
  }

  // Resolve hierarchy and sprite/buildable ownership once per entity instead
  // of repeating it inside every sort comparison.
  std::vector<IsoRenderable2D> entities;
  for (const Entity &entity : world.entities) {
    if (!entity.enabled || !entity.hasComponent<IsoTransformComponent>() ||
        entity.hasComponent<IsoGridComponent>())
      continue;
    entities.push_back(
        {.entity = &entity,
         .transform = worldIsoTransform(world, entity),
         .sprite = entity.component<SpriteComponent>(),
         .buildable = entity.component<BuildableComponent>()});
  }
  std::ranges::stable_sort(
      entities, [](const IsoRenderable2D &left, const IsoRenderable2D &right) {
        const auto leftLayer =
            left.sprite != nullptr ? std::string_view(left.sprite->layer)
                                    : std::string_view{};
        const auto rightLayer =
            right.sprite != nullptr ? std::string_view(right.sprite->layer)
                                     : std::string_view{};
        const auto key = [](const IsoRenderable2D &entry,
                             const std::string_view layer) {
          return std::tuple{
              entry.sprite != nullptr ? entry.sprite->sortingOrder : 0, layer,
              entry.transform.tile.x + entry.transform.tile.y +
                  entry.transform.height,
              std::string_view(entry.entity->id)};
        };
        return key(left, leftLayer) < key(right, rightLayer);
      });

  for (const IsoRenderable2D &entry : entities) {
    const Entity *entity = entry.entity;
    Vec2 renderTile = entry.transform.tile;
    if (entry.buildable != nullptr) {
      renderTile.x += (entry.transform.footprint.x - 1.0F) * 0.5F;
      renderTile.y += (entry.transform.footprint.y - 1.0F) * 0.5F;
    }
    Vec2 worldPosition = isometric::tileToWorld(grid, renderTile);
    worldPosition.y += entry.transform.height;
    const Vec2 screen = projection.point(worldPosition);
    const auto *sprite = entry.sprite;
    const auto *buildable = entry.buildable;
    const std::string textureId = sprite != nullptr      ? sprite->texture
                                  : buildable != nullptr ? buildable->asset
                                                         : "";
    const TextureView2D texture = textures_.resolve(textureId);
    const float footprintScale =
        std::max(entry.transform.footprint.x + entry.transform.footprint.y,
                  1.0F);
    const float width = sprite != nullptr && sprite->size.x > 0.0F
                            ? sprite->size.x * projection.ppu
                            : footprintScale * projection.ppu * 0.62F;
    const float height =
        sprite != nullptr && sprite->size.y > 0.0F
            ? sprite->size.y * projection.ppu
            : footprintScale * projection.ppu * grid.cellHeight * 0.95F;
    const float bottomOffset =
        footprintScale * grid.cellHeight * projection.ppu * 0.5F;
    const float pivotX = sprite != nullptr ? sprite->pivot.x : 0.5F;
    const float pivotY = sprite != nullptr ? sprite->pivot.y : 1.0F;
    if (texture.handle) {
      if (!canvas_.imageTransformed(
              texture.handle, screen.x, screen.y + bottomOffset, width, height,
              pivotX, pivotY, 0.0F, {},
              sprite != nullptr ? packVertexColorRgba8(sprite->color)
                                : 0xffffffffU))
        return false;
    } else {
      const IsoSpriteVisual2D visual = isoSpriteVisual2D(
          sprite, {screen.x, screen.y + bottomOffset}, width, height);
      bool drawn = false;
      if (visual.shape == IsoSpriteShape2D::Rectangle) {
        drawn = canvas_.solid(visual.bounds, visual.color);
      } else {
        const float centerX = visual.bounds.x + visual.bounds.width * 0.5F;
        const float centerY = visual.bounds.y + visual.bounds.height * 0.5F;
        const float radius =
            std::min(visual.bounds.width, visual.bounds.height) * 0.5F;
        drawn = canvas_.circle(
            centerX, centerY, radius, visual.color,
            visual.shape == IsoSpriteShape2D::Circle ? 32 : 3);
      }
      if (!drawn)
        return false;
    }
  }
  return true;
}

} // namespace demi::runtime::render
