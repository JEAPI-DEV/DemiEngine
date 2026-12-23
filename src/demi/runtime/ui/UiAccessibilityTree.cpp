#include "demi/runtime/ui/UiLayoutEngine.h"
#include "demi/runtime/ui/UiAccessibilityTree.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace demi::runtime::ui {
namespace {

UiAccessibilityRole roleFor(const std::string_view type) {
  if (type == "container" || type == "panel")
    return UiAccessibilityRole::Group;
  if (type == "label" || type == "text")
    return UiAccessibilityRole::StaticText;
  if (type == "image")
    return UiAccessibilityRole::Image;
  if (type == "button" || type == "virtual_button")
    return UiAccessibilityRole::Button;
  if (type == "toggle")
    return UiAccessibilityRole::CheckBox;
  if (type == "slider")
    return UiAccessibilityRole::Slider;
  if (type == "text_input")
    return UiAccessibilityRole::TextField;
  if (type == "scroll")
    return UiAccessibilityRole::ScrollArea;
  if (type == "list")
    return UiAccessibilityRole::List;
  if (type == "progress")
    return UiAccessibilityRole::ProgressBar;
  if (type == "modal")
    return UiAccessibilityRole::Dialog;
  if (type == "virtual_stick")
    return UiAccessibilityRole::Joystick;
  return UiAccessibilityRole::Generic;
}

std::string labelFor(const UiNode &node, const UiAccessibilityRole role) {
  if (!node.accessibilityLabel.empty())
    return node.accessibilityLabel;
  if (role == UiAccessibilityRole::StaticText ||
      role == UiAccessibilityRole::Button ||
      role == UiAccessibilityRole::CheckBox)
    return node.text;
  if (role == UiAccessibilityRole::TextField)
    return node.placeholder;
  return {};
}

bool isSemanticallyExposed(const UiNode &node, const UiAccessibilityRole role,
                           const std::string_view label) {
  if (node.accessibilityHidden)
    return false;
  if (role == UiAccessibilityRole::Group ||
      role == UiAccessibilityRole::Generic ||
      role == UiAccessibilityRole::Image ||
      role == UiAccessibilityRole::StaticText)
    return !label.empty();
  return true;
}

Rect safeBounds(const Rect bounds) {
  return {
      .x = std::isfinite(bounds.x) ? bounds.x : 0.0F,
      .y = std::isfinite(bounds.y) ? bounds.y : 0.0F,
      .width =
          std::isfinite(bounds.width) ? std::max(bounds.width, 0.0F) : 0.0F,
      .height =
          std::isfinite(bounds.height) ? std::max(bounds.height, 0.0F) : 0.0F,
  };
}

Rect intersectBounds(const Rect first, const Rect second) {
  const float left = std::max(first.x, second.x);
  const float top = std::max(first.y, second.y);
  const float right = std::min(first.x + first.width, second.x + second.width);
  const float bottom =
      std::min(first.y + first.height, second.y + second.height);
  return {.x = left,
          .y = top,
          .width = std::max(right - left, 0.0F),
          .height = std::max(bottom - top, 0.0F)};
}

} // namespace

std::vector<UiAccessibilityNode>
UiAccessibilityTree::snapshot(const UiDocument &document) {
  UiLayoutEngine{}.ensure(document, document.canvasSize);
  const std::size_t count = document.nodes.size();
  std::unordered_map<std::string_view, std::size_t> nodesById;
  nodesById.reserve(count);
  for (std::size_t index = 0; index < count; ++index)
    nodesById.try_emplace(document.nodes[index].id, index);

  constexpr std::size_t None = static_cast<std::size_t>(-1);
  const auto parentIndex = [&](const UiNode &node) -> std::size_t {
    if (node.parent.empty())
      return None;
    const auto parent = nodesById.find(node.parent);
    return parent == nodesById.end() ? None : parent->second;
  };

  // Memoized top-down state avoids allocating a visited set for every node.
  // A node is available when it and every reachable ancestor are visible and
  // not accessibility-hidden; cycles are unavailable.
  std::vector<std::uint8_t> availability(count, 0);
  const auto isAvailable = [&](const auto &self, const std::size_t index) -> bool {
    std::uint8_t &state = availability[index];
    if (state == 2)
      return true;
    if (state != 0)
      return false;
    const UiNode &node = document.nodes[index];
    if (!node.visible || node.accessibilityHidden) {
      state = 3;
      return false;
    }
    state = 1;
    const std::size_t parent = parentIndex(node);
    const bool result = parent == None ? true : self(self, parent);
    state = result ? 2 : 3;
    return result;
  };
  std::vector<std::uint8_t> disabled(count, 0);
  const auto isDisabled = [&](const auto &self, const std::size_t index) -> bool {
    std::uint8_t &state = disabled[index];
    if (state == 2)
      return true;
    if (state != 0)
      return false;
    const UiNode &node = document.nodes[index];
    if (node.disabled) {
      state = 2;
      return true;
    }
    state = 1;
    const std::size_t parent = parentIndex(node);
    const bool result = parent == None ? false : self(self, parent);
    state = result ? 2 : 3;
    return result;
  };

  std::vector<std::uint8_t> exposed(count, 0);
  for (std::size_t index = 0; index < count; ++index) {
    const UiNode &node = document.nodes[index];
    if (nodesById.find(node.id)->second != index)
      continue;
    const UiAccessibilityRole role = roleFor(node.type);
    if (isAvailable(isAvailable, index) &&
        isSemanticallyExposed(node, role, labelFor(node, role)))
      exposed[index] = 1;
  }

  const auto exposedParent = [&](const UiNode &node) -> std::string {
    std::size_t steps = 0;
    std::size_t parent = parentIndex(node);
    while (parent != None && steps++ < count) {
      if (exposed[parent] != 0)
        return document.nodes[parent].id;
      parent = parentIndex(document.nodes[parent]);
    }
    return {};
  };
  const auto clippedBounds = [&](const UiNode &node) -> Rect {
    Rect bounds = safeBounds(node.resolved);
    std::size_t steps = 0;
    std::size_t parent = parentIndex(node);
    while (parent != None && steps++ < count) {
      const UiNode &ancestor = document.nodes[parent];
      if (ancestor.type == "scroll")
        bounds = intersectBounds(bounds, safeBounds(ancestor.resolved));
      parent = parentIndex(ancestor);
    }
    return bounds;
  };

  std::vector<UiAccessibilityNode> result;
  for (std::size_t index = 0; index < count; ++index) {
    if (exposed[index] == 0)
      continue;
    const UiNode &node = document.nodes[index];
    const UiAccessibilityRole role = roleFor(node.type);
    const Rect bounds = clippedBounds(node);
    result.push_back({
        .id = node.id,
        .parent = exposedParent(node),
        .role = role,
        .label = labelFor(node, role),
        .description = node.accessibilityDescription,
        .valueText =
            role == UiAccessibilityRole::TextField ? node.text : std::string{},
        .bounds = bounds,
        .value = node.value,
        .minimum = node.minimum,
        .maximum = node.maximum,
        .focused = document.focusedId == node.id,
        .disabled = isDisabled(isDisabled, index),
        .checked = node.checked,
        .focusable = node.focusable,
        .offscreen = bounds.width <= 0.0F || bounds.height <= 0.0F,
    });
  }
  return result;
}

std::string_view uiAccessibilityRoleName(const UiAccessibilityRole role) {
  switch (role) {
  case UiAccessibilityRole::Generic:
    return "generic";
  case UiAccessibilityRole::Group:
    return "group";
  case UiAccessibilityRole::StaticText:
    return "static_text";
  case UiAccessibilityRole::Image:
    return "image";
  case UiAccessibilityRole::Button:
    return "button";
  case UiAccessibilityRole::CheckBox:
    return "check_box";
  case UiAccessibilityRole::Slider:
    return "slider";
  case UiAccessibilityRole::TextField:
    return "text_field";
  case UiAccessibilityRole::ScrollArea:
    return "scroll_area";
  case UiAccessibilityRole::List:
    return "list";
  case UiAccessibilityRole::ProgressBar:
    return "progress_bar";
  case UiAccessibilityRole::Dialog:
    return "dialog";
  case UiAccessibilityRole::Joystick:
    return "joystick";
  }
  return "generic";
}

} // namespace demi::runtime::ui
