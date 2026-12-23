#pragma once

#include "demi/runtime/render/backend/Canvas2D.h"
#include "demi/runtime/render/backend/FontAtlas2D.h"
#include "demi/runtime/render/backend/TextureLibrary2D.h"
#include "demi/runtime/render/bgfx2d/ColorPacking2D.h"
#include "demi/runtime/render/bgfx2d/TextureAnimation2D.h"
#include "demi/runtime/ui/UiModel.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace demi::runtime::ui {
class TextLayoutCache;
}

namespace demi::runtime::render {

using UiTextureLookup = std::function<TextureView2D(std::string_view)>;

// Position-only labels use their measured text as the clipping rectangle.
// Explicit dimensions remain authoritative for wrapping and alignment.
[[nodiscard]] Rect2D uiTextBounds(Rect2D authored, float measuredWidth,
                                  float measuredHeight);

// Images fit within the authored rectangle without distorting their source.
[[nodiscard]] Rect2D uiImageBounds(Rect2D bounds, float sourceWidth,
                                   float sourceHeight);

// A shared presentation policy keeps caret behavior deterministic in renderer
// tests and consistent for every text input.
[[nodiscard]] bool uiCaretVisible(float animationTime);

class UiCanvasRenderer {
public:
  UiCanvasRenderer(Canvas2D &canvas, FontAtlas2D &font,
                   UiTextureLookup textureLookup = {},
                   const std::unordered_map<std::string, TextureAnimation2D>
                       *animations = nullptr,
                   float animationTime = 0.0F,
                   ui::TextLayoutCache *textLayoutCache = nullptr);

  [[nodiscard]] bool draw(const ui::UiDocument &document,
                          std::uint16_t viewportWidth,
                          std::uint16_t viewportHeight);

private:
  [[nodiscard]] ScissorRect clipFor(const ui::UiDocument &document,
                                    const ui::UiNode &node, float scaleX,
                                    float scaleY) const;
  [[nodiscard]] bool drawNode(const ui::UiNode &node, float scaleX,
                              float scaleY, ScissorRect scissor, bool focused);
  [[nodiscard]] TextureView2D imageTexture(const ui::UiNode &node) const;

  Canvas2D &canvas_;
  FontAtlas2D &font_;
  UiTextureLookup textureLookup_;
  const std::unordered_map<std::string, TextureAnimation2D> *animations_;
  float animationTime_;
  std::string_view locale_;
  ui::TextLayoutCache *textLayoutCache_ = nullptr;
};

} // namespace demi::runtime::render
