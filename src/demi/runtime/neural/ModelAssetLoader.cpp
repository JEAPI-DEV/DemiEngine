#include "demi/runtime/neural/ModelAssetLoader.h"
#include "demi/assets/NeuralModelAsset.h"

#include <iostream>
#include <nlohmann/json.hpp>

namespace demi::runtime::neural {
namespace {
class ModelAssetLoader final : public assets::AssetResourceLoader {
public:
  explicit ModelAssetLoader(std::shared_ptr<NeuralService> service)
      : service_(std::move(service)) {
    if (!service_) {
      throw std::invalid_argument(
          "Neural model loader requires an inference service");
    }
  }
  bool supports(const AssetManifest &asset) const override {
    return asset.type == "NeuralModel";
  }
  std::optional<assets::DecodedAsset>
  readAndDecode(const AssetManifest &asset, const std::atomic_bool &cancelled,
                std::string &error) override {
    error.clear();
    try {
      if (cancelled.load()) {
        throw std::runtime_error("Neural model load cancelled");
      }
      const auto settings = nlohmann::json::parse(
          asset.settingsJson.empty() ? "{}" : asset.settingsJson);
      const auto options = assets::parseNeuralModelSettings(settings);
      const auto bytes =
          assets::readNeuralModelBytes(asset.sourcePath, &cancelled);
      auto model = Model::load(bytes, options);
      if (cancelled.load()) {
        throw std::runtime_error("Neural model load cancelled");
      }
      return assets::DecodedAsset{.payload = model,
                                  .decodedBytes = model->sourceBytes(),
                                  .residentBytes = model->sourceBytes()};
    } catch (const std::exception &failure) {
      error = failure.what();
      return std::nullopt;
    }
  }
  bool upload(const AssetManifest &asset, const assets::DecodedAsset &decoded,
              std::string &error) override {
    try {
      auto model = std::static_pointer_cast<Model>(decoded.payload);
      if (!model) {
        throw std::invalid_argument(
            "Neural model publication has no prepared payload");
      }
      service_->publish(asset.id, model);
      const auto &execution = model->executionInfo();
      if (execution.cpu_fallback) {
        std::cerr << "[demi] [neural] " << asset.id << " requested "
                  << execution.requested_provider << ", selected "
                  << execution.actual_provider
                  << "; CPU fallback: " << execution.fallback_reason << '\n';
      }
      error.clear();
      return true;
    } catch (const std::exception &failure) {
      error = failure.what();
      return false;
    }
  }
  void unload(std::string_view id) override { service_->unload(id); }
  std::string_view backendName() const override { return "neural-inference"; }

private:
  std::shared_ptr<NeuralService> service_;
};
} // namespace
std::shared_ptr<assets::AssetResourceLoader>
createModelAssetLoader(std::shared_ptr<NeuralService> service) {
  return std::make_shared<ModelAssetLoader>(std::move(service));
}
} // namespace demi::runtime::neural
