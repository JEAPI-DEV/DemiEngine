#include "demi/runtime/ui/UiLayoutEngine.h"
#include "demi/runtime/ui/UiPresentation.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>

namespace demi::runtime::ui {

bool uiPointInsideScrollClip(const UiDocument &document, const UiNode &node,
                             Vec2 point) {
  UiLayoutEngine{}.ensure(document, document.canvasSize);
  std::string parent = node.parent;
  for (std::size_t depth = 0; !parent.empty() && depth < document.nodes.size();
       ++depth) {
    const auto found = std::ranges::find(document.nodes, parent, &UiNode::id);
    if (found == document.nodes.end())
      return false;
    const auto &rect = found->resolved;
    if (found->type == "scroll" &&
        (point.x < rect.x || point.y < rect.y ||
         point.x > rect.x + rect.width || point.y > rect.y + rect.height))
      return false;
    parent = found->parent;
  }
  return parent.empty();
}

Color uiPanelFillColor(const UiNode &node) {
  return node.backgroundColor;
}

std::vector<UiPresentationNode>
buildUiPresentation(const UiDocument &document) {
  UiLayoutEngine{}.ensure(document, document.canvasSize);
  if (!document.presentationDirty_) {
    std::vector<UiPresentationNode> result;
    result.reserve(document.presentationCache_.size());
    for (const auto &entry : document.presentationCache_) {
      result.push_back({.node = &document.nodes[entry.nodeIndex],
                        .effectiveLayer = entry.effectiveLayer,
                        .visible = entry.visible});
    }
    return result;
  }

  std::unordered_map<std::string, std::size_t> indexById;
  indexById.reserve(document.nodes.size());
  for (std::size_t index = 0; index < document.nodes.size(); ++index)
    indexById.emplace(document.nodes[index].id, index);

  std::vector<UiPresentationNode> result(document.nodes.size());
  std::vector<unsigned char> state(document.nodes.size(), 0);
  std::function<void(std::size_t)> resolve = [&](const std::size_t index) {
    if (state[index] == 2)
      return;
    const UiNode &node = document.nodes[index];
    result[index] = {
        .node = &node, .effectiveLayer = node.layer, .visible = node.visible};
    if (state[index] == 1) {
      result[index].visible = false;
      return;
    }

    state[index] = 1;
    if (!node.parent.empty()) {
      const auto parent = indexById.find(node.parent);
      if (parent == indexById.end()) {
        result[index].visible = false;
      } else {
        resolve(parent->second);
        if (state[parent->second] == 1) {
          result[index].visible = false;
          result[parent->second].visible = false;
        } else {
          result[index].effectiveLayer += result[parent->second].effectiveLayer;
          result[index].visible =
              result[index].visible && result[parent->second].visible;
        }
      }
    }
    state[index] = 2;
  };

  for (std::size_t index = 0; index < document.nodes.size(); ++index)
    resolve(index);

  std::stable_sort(
      result.begin(), result.end(),
      [](const UiPresentationNode &left, const UiPresentationNode &right) {
        return left.effectiveLayer < right.effectiveLayer;
      });

  document.presentationCache_.clear();
  document.presentationCache_.reserve(result.size());
  for (const auto &item : result) {
    document.presentationCache_.push_back(
        {.nodeIndex = static_cast<std::size_t>(item.node - document.nodes.data()),
         .effectiveLayer = item.effectiveLayer,
         .visible = item.visible});
  }
  document.presentationDirty_ = false;
  return result;
}

} // namespace demi::runtime::ui
