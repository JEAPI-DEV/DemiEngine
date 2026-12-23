#include "demi/runtime/render/bgfx2d/SpriteCanvasRenderer.h"

#include "demi/runtime/physics/PhysicsPresentation2D.h"
#include "demi/runtime/render/bgfx2d/ColorPacking2D.h"
#include "demi/runtime/scene/WorldQueries.h"
#include "demi/runtime/scene/components/2dcomponents/IsoTransformComponent.h"
#include "demi/runtime/scene/components/2dcomponents/SpriteAnimator2DComponent.h"
#include "demi/runtime/scene/components/2dcomponents/SpriteComponent.h"
#include "demi/runtime/scene/components/2dcomponents/Transform2DComponent.h"

#include <algorithm>
#include <cmath>
#include <ranges>
#include <tuple>
#include <vector>

namespace demi::runtime::render {

SpriteCanvasRenderer::SpriteCanvasRenderer(
    Canvas2D &canvas, TextureLibrary2D &textures,
    const std::unordered_map<std::string, TextureAnimation2D> *animations,
    const MaterialLibrary *materials)
    : canvas_(canvas), textures_(textures), animations_(animations),
      materials_(materials) {}

bool SpriteCanvasRenderer::draw(const World &world,
                                const Camera2DComponent &camera,
                                const Vec2 cameraPosition,
                                const std::uint16_t viewportWidth,
                                const std::uint16_t viewportHeight,
                                const float animationTime,
                                const float physicsInterpolationAlpha) {
  const float ppu =
      viewportHeight / std::max(camera.orthographicSize * 2.0F, 1.0F);
  struct SpriteEntry {
    const Entity *entity;
    const SpriteComponent *sprite;
  };
  std::vector<SpriteEntry> sprites;
  for (const Entity &entity : world.entities) {
    if (!entity.enabled) {
      continue;
    }
    const auto *sprite = entity.component<SpriteComponent>();
    if (sprite != nullptr && !entity.hasComponent<IsoTransformComponent>()) {
      sprites.push_back({.entity = &entity, .sprite = sprite});
    }
  }
  std::ranges::stable_sort(
      sprites, [](const SpriteEntry &left, const SpriteEntry &right) {
        const auto &leftSprite = *left.sprite;
        const auto &rightSprite = *right.sprite;
        return std::tie(leftSprite.sortingOrder, leftSprite.layer,
                        left.entity->id) < std::tie(rightSprite.sortingOrder,
                                                    rightSprite.layer,
                                                    right.entity->id);
      });

  for (const SpriteEntry &entry : sprites) {
    const Entity *entity = entry.entity;
    const SpriteComponent &sprite = *entry.sprite;
    const Vec2 position = physicsPresentationWorldPosition2D(
        world, *entity, physicsInterpolationAlpha);
    const float screenX =
        viewportWidth * 0.5F + (position.x - cameraPosition.x) * ppu;
    const float screenY =
        viewportHeight * 0.5F - (position.y - cameraPosition.y) * ppu;
    const Vec2 scale = worldScale2D(world, *entity);
    const float width =
        (sprite.size.x > 0.0F ? sprite.size.x : 1.0F) * std::abs(scale.x) * ppu;
    const float height =
        (sprite.size.y > 0.0F ? sprite.size.y : 1.0F) * std::abs(scale.y) * ppu;
    // Conservative bounding circle around the sprite anchor: skips material,
    // texture and draw work for content entirely outside the view.
    const float radius = std::hypot(width, height);
    if (screenX + radius < 0.0F || screenX - radius > viewportWidth ||
        screenY + radius < 0.0F || screenY - radius > viewportHeight) {
      continue;
    }
    const std::uint32_t color = packVertexColorRgba8(sprite.color);
    const MaterialBinding *material =
        materials_ == nullptr ? nullptr : materials_->find(sprite.material);
    const ProgramHandle program =
        material == nullptr ? ProgramHandle{} : material->program;
    const std::uint32_t uniformSet =
        material == nullptr ? 0U : material->uniformSet;
    const BlendMode blend =
        material == nullptr ? BlendMode::Alpha : material->state.blend;
    if (material != nullptr)
      canvas_.setUniformSet(material->uniformSet, material->uniforms);
    ScissorRect scissor;
    if (sprite.maskSize.x > 0.0F && sprite.maskSize.y > 0.0F) {
      const float maskWidth = sprite.maskSize.x * ppu;
      const float maskHeight = sprite.maskSize.y * ppu;
      scissor = {
          .x = static_cast<std::uint16_t>(std::max(
              screenX + sprite.maskOffset.x * ppu - maskWidth * 0.5F, 0.0F)),
          .y = static_cast<std::uint16_t>(std::max(
              screenY - sprite.maskOffset.y * ppu - maskHeight * 0.5F, 0.0F)),
          .width = static_cast<std::uint16_t>(std::max(maskWidth, 1.0F)),
          .height = static_cast<std::uint16_t>(std::max(maskHeight, 1.0F)),
      };
    }

    const std::string &textureAsset = sprite.texture.empty() &&
                                              material != nullptr &&
                                              !material->albedoTexture.empty()
                                          ? material->albedoTexture
                                          : sprite.texture;
    TextureView2D texture;
    const auto *animator = entity->component<SpriteAnimator2DComponent>();
    if (animator != nullptr) {
      texture = textures_.resolve(textureAsset + "#" +
                                  std::to_string(animator->currentFrame));
    }
    if (!texture.handle && animations_ != nullptr) {
      if (const auto found = animations_->find(textureAsset);
          found != animations_->end() && found->second.frameCount > 0) {
        const std::size_t frame =
            textureAnimationFrameAt(found->second, animationTime);
        texture = textures_.resolve(textureAsset + "#" + std::to_string(frame));
      }
    }
    if (!texture.handle) {
      texture = textures_.resolve(textureAsset);
    }
    if (!texture.handle) {
      if (sprite.shape == "circle") {
        if (!canvas_.circle(screenX, screenY, std::min(width, height) * 0.5F,
                            color, 32, blend, scissor, program, uniformSet)) {
          return false;
        }
      } else if (sprite.shape == "triangle") {
        if (!canvas_.circle(screenX, screenY, std::min(width, height) * 0.5F,
                            color, 3, blend, scissor, program, uniformSet)) {
          return false;
        }
      } else if (!canvas_.imageTransformed(
                     canvas_.whiteTexture(), screenX, screenY, width, height,
                     sprite.pivot.x, sprite.pivot.y,
                     -physicsPresentationWorldRotation2D(
                         world, *entity, physicsInterpolationAlpha),
                     {}, color, blend, scissor, program, uniformSet)) {
        return false;
      }
      continue;
    }

    float sourceX = sprite.sourcePosition.x;
    float sourceY = sprite.sourcePosition.y;
    float sourceWidth =
        sprite.sourceSize.x > 0.0F ? sprite.sourceSize.x : texture.width;
    float sourceHeight =
        sprite.sourceSize.y > 0.0F ? sprite.sourceSize.y : texture.height;
    if (sprite.sourceNormalized) {
      sourceX *= texture.width;
      sourceY *= texture.height;
      sourceWidth = sprite.sourceSize.x > 0.0F
                        ? sprite.sourceSize.x * texture.width
                        : texture.width;
      sourceHeight = sprite.sourceSize.y > 0.0F
                         ? sprite.sourceSize.y * texture.height
                         : texture.height;
    }
    if (animator != nullptr && animator->frameSize.x > 0.0F &&
        animator->frameSize.y > 0.0F) {
      sourceWidth = animator->frameSize.x;
      sourceHeight = animator->frameSize.y;
      const int columns =
          std::max(static_cast<int>(texture.width / sourceWidth), 1);
      sourceX = (animator->currentFrame % columns) * sourceWidth;
      sourceY = (animator->currentFrame / columns) * sourceHeight;
    }
    TextureRegion2D source{
        .u0 = sourceX / texture.width,
        .v0 = sourceY / texture.height,
        .u1 = (sourceX + sourceWidth) / texture.width,
        .v1 = (sourceY + sourceHeight) / texture.height,
    };
    if (sprite.flipX)
      std::swap(source.u0, source.u1);
    if (sprite.flipY)
      std::swap(source.v0, source.v1);
    const float rotation = -physicsPresentationWorldRotation2D(
        world, *entity, physicsInterpolationAlpha);
    const bool sliced = sprite.sliceStart.x > 0.0F ||
                        sprite.sliceStart.y > 0.0F ||
                        sprite.sliceEnd.x > 0.0F || sprite.sliceEnd.y > 0.0F;
    if (sliced && std::abs(rotation) < 0.0001F && !sprite.flipX &&
        !sprite.flipY) {
      if (!canvas_.ninePatch(
              texture.handle,
              {.x = screenX - sprite.pivot.x * width,
               .y = screenY - sprite.pivot.y * height,
               .width = width,
               .height = height},
              source,
              NinePatch2D{
                  .left = sprite.sliceStart.x,
                  .top = sprite.sliceStart.y,
                  .right = sprite.sliceEnd.x,
                  .bottom = sprite.sliceEnd.y,
                  .center =
                      {.u0 = (sourceX + sprite.sliceStart.x) / texture.width,
                       .v0 = (sourceY + sprite.sliceStart.y) / texture.height,
                       .u1 = (sourceX + sourceWidth - sprite.sliceEnd.x) /
                             texture.width,
                       .v1 = (sourceY + sourceHeight - sprite.sliceEnd.y) /
                             texture.height},
              },
              color, blend, scissor, program, uniformSet)) {
        return false;
      }
    } else if (!canvas_.imageTransformed(
                   texture.handle, screenX, screenY, width, height,
                   sprite.pivot.x, sprite.pivot.y, rotation, source, color,
                   blend, scissor, program, uniformSet)) {
      return false;
    }
  }
  return true;
}

} // namespace demi::runtime::render
