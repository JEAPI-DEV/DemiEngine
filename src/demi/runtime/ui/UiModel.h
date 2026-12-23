#pragma once
#include "demi/core/StringHash.h"
#include "demi/runtime/ui/UiImageSkin.h"

#include "demi/runtime/scene/model/SceneTypes.h"
#include "demi/runtime/ui/TextEditingEngine.h"
#include "demi/runtime/ui/UiEvent.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace demi::runtime::ui {

struct UiPresentationNode;
[[nodiscard]] std::vector<UiPresentationNode>
buildUiPresentation(const struct UiDocument &document);

struct Insets {
  float left = 0.0F;
  float top = 0.0F;
  float right = 0.0F;
  float bottom = 0.0F;
};

struct Rect {
  float x = 0.0F;
  float y = 0.0F;
  float width = 0.0F;
  float height = 0.0F;
};

enum class LayoutDirection { None, Row, Column, Grid };
enum class Alignment { Start, Center, End, Stretch };
enum class TextWrapMode { None, Word, Grapheme };
enum class TextOverflowMode { Visible, Clip, Ellipsis };

struct LayoutSpec {
  Vec2 position{};
  Vec2 size{};
  Vec2 anchorMin{};
  Vec2 anchorMax{};
  // Derived from dock shorthand; explicit anchors retain their origin
  // semantics.
  Vec2 dockPivot{};
  Vec2 minSize{};
  Vec2 maxSize{};
  Insets margin{};
  Insets padding{};
  LayoutDirection direction = LayoutDirection::None;
  Alignment alignment = Alignment::Start;
  float gap = 0.0F;
  int columns = 1;
};

struct UiActionEffect {
  std::vector<std::string> show;
  std::vector<std::string> hide;
  std::string focus;
};

struct UiNode {
  std::string id;
  std::string sceneOwner;
  std::string parent;
  std::string type;
  std::string style;
  std::string text;
  std::string textTemplate;
  std::string font;
  std::string placeholder;
  std::string placeholderTemplate;
  std::string placeholderLocalizationKey;
  std::string localizationKey;
  std::string texture;
  std::string animation;
  std::string action;
  std::unordered_map<std::string, UiActionEffect> actionEffects;
  std::string control;
  std::string accessibilityLabel;
  std::string accessibilityDescription;
  std::string script;
  LayoutSpec layout;
  mutable Rect resolved;
  Color color{1.0F, 1.0F, 1.0F, 1.0F};
  Color backgroundColor{0.0F, 0.0F, 0.0F, 0.0F};
  Color borderColor{1.0F, 1.0F, 1.0F, 0.20F};
  Color hoverColor{};
  Color textColor{1.0F, 1.0F, 1.0F, 1.0F};
  Vec2 sourcePosition{};
  Vec2 sourceSize{};
  UiImageSkin imageSkin;
  int layer = 0;
  int animationFrame = 0;
  float value = 0.0F;
  float minimum = 0.0F;
  float maximum = 1.0F;
  float fontSize = 20.0F;
  float lineSpacing = 0.0F;
  std::size_t maxLines = 0;
  TextWrapMode textWrap = TextWrapMode::None;
  TextOverflowMode textOverflow = TextOverflowMode::Clip;
  Alignment textHorizontalAlignment = Alignment::Start;
  Alignment textVerticalAlignment = Alignment::Start;
  float scale = 1.0F;
  float cornerRadius = 0.0F;
  float borderWidth = 0.0F;
  float radius = 0.0F;
  float deadzone = 0.15F;
  bool visible = true;
  bool disabled = false;
  bool focusable = false;
  bool blocksPointer = false;
  bool checked = false;
  bool hovered = false;
  bool accessibilityHidden = false;
  // Safe-area layout is the default for readable and interactive content.
  // Decorative nodes can opt out to draw behind display cutouts and system
  // insets without forcing their siblings out of the safe area.
  bool respectsSafeArea = true;
  TextEditState textEdit;
};

struct UiNodeHandle {
  std::string id;
  std::uint64_t generation = 0;
  [[nodiscard]] explicit operator bool() const {
    return !id.empty() && generation != 0;
  }
  auto operator<=>(const UiNodeHandle &) const = default;
};

struct UiPresentationCacheEntry {
  std::size_t nodeIndex = 0;
  int effectiveLayer = 0;
  bool visible = false;
};

struct UiStyle {
  Color color{1.0F, 1.0F, 1.0F, 1.0F};
  Color backgroundColor{};
  Insets padding{};
  float gap = 0.0F;
  float fontSize = 0.0F;
  bool hasFontSize = false;
  Color textColor{1.0F, 1.0F, 1.0F, 1.0F};
  bool hasTextColor = false;
  Vec2 minSize{};
  bool hasMinSize = false;
  float controlHeight = 0.0F;
  bool hasControlHeight = false;
  float rowHeight = 0.0F;
  bool hasRowHeight = false;
};

struct UiDocument {
  Vec2 canvasSize{960.0F, 540.0F};
  Insets safeArea{};
  std::vector<UiNode> nodes;
  std::unordered_map<std::string, UiStyle> styles;
  std::unordered_map<std::string, std::string> localization;
  std::unordered_set<std::string> declaredVariables;
  std::unordered_map<std::string, std::string> variables;
  std::unordered_map<std::string, std::unordered_map<std::string, std::string>>
      locales;
  std::string locale;
  std::unordered_map<std::string, std::string> actionMap;
  std::unordered_map<std::string, UiActionEffect> actionEffects;
  std::string focusedId;
  std::unordered_map<std::int64_t, std::string> pointerCaptures;
  std::unordered_map<std::int64_t, std::string> pointerHoverIds;
  std::unordered_map<std::int64_t, Vec2> pointerPositions;
  std::unordered_map<std::int64_t, Vec2> pointerPressPositions;
  std::unordered_set<std::int64_t> draggingPointers;
  std::vector<UiEvent> events;
  std::unordered_map<std::string, std::uint64_t> generations;
  std::uint64_t nextGeneration = 1;

  // Geometry is derived from node layout/visibility and viewport inputs.
  // Mutation owners invalidate it; geometry consumers resolve it on demand.
  void invalidateLayout() {
    layoutDirty_ = true;
    presentationDirty_ = true;
  }
  [[nodiscard]] std::uint64_t layoutRevision() const { return layoutRevision_; }

  // Stable-ID lookup reused by layout, interaction, state, events and
  // renderers. The index validates every hit; a stale or missing entry falls
  // back to the authoritative vector and refreshes the index only on a match,
  // so genuine misses (common for optional HUD nodes) stay allocation-free.
  [[nodiscard]] const UiNode *findNode(const std::string_view id) const {
    if (id.empty())
      return nullptr;
    if (nodeIndexSize_ != nodes.size())
      rebuildNodeIndex();
    const auto found = nodeIndex_.find(id);
    if (found != nodeIndex_.end() && found->second < nodes.size() &&
        nodes[found->second].id == id)
      return &nodes[found->second];
    const auto match = std::ranges::find(nodes, id, &UiNode::id);
    if (match == nodes.end())
      return nullptr;
    rebuildNodeIndex();
    return &*match;
  }
  [[nodiscard]] UiNode *findNode(const std::string_view id) {
    return const_cast<UiNode *>(std::as_const(*this).findNode(id));
  }

private:
  friend class UiLayoutEngine;
  friend std::vector<UiPresentationNode>
  buildUiPresentation(const UiDocument &document);
  void rebuildNodeIndex() const {
    nodeIndex_.clear();
    nodeIndex_.reserve(nodes.size());
    for (std::size_t index = 0; index < nodes.size(); ++index)
      nodeIndex_.try_emplace(nodes[index].id, index);
    nodeIndexSize_ = nodes.size();
  }
  mutable bool layoutDirty_ = true;
  mutable Vec2 layoutViewport_{};
  mutable std::uint64_t layoutRevision_ = 0;
  mutable bool presentationDirty_ = true;
  mutable std::vector<UiPresentationCacheEntry> presentationCache_;
  mutable std::unordered_map<std::string, std::size_t, demi::StringHash,
                              std::equal_to<>> nodeIndex_;
  mutable std::size_t nodeIndexSize_ = 0;
};

} // namespace demi::runtime::ui
