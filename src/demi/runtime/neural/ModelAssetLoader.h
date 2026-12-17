#pragma once
#include "demi/assets/AssetGroup.h"
#include "demi/runtime/neural/NeuralService.h"

namespace demi::runtime::neural {
[[nodiscard]] std::shared_ptr<assets::AssetResourceLoader>
createModelAssetLoader(std::shared_ptr<NeuralService> service);
} // namespace demi::runtime::neural
