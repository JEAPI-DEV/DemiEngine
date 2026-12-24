#include "demi/assets/AssetRegistry.h"
#include "demi/assets/DataAssetContent.h"
#include "demi/assets/DataDocument.h"
#include "demi/assets/TerrainAsset.h"
#include "demi/assets/TerrainRegionAsset.h"
#include "demi/runtime/terrain/RegionalTerrainSampler.h"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace {
using namespace demi;
using namespace demi::assets;

std::shared_ptr<const DataDocument> document(const nlohmann::json &value) {
  const auto result = parseDataDocument(value.dump());
  assert(result.document);
  return result.document;
}

void authoredGraphReferences() {
  const auto project =
      std::filesystem::path(DEMI_SOURCE_DIR) / "examples/terrain_3d";
  const auto registry = loadAssetRegistry(project);
  assert(!hasErrors(registry.diagnostics));
  const auto *terrain =
      findAsset(registry, "asset://terrain/regions/alpine_terrain");
  assert(terrain);
  const auto source = loadTerrainAssetSource(*terrain);
  const auto config =
      loadTerrainRegionSource(registry, "asset://terrain/regions/alpine");
  assert(config.recipe.toJson() ==
         runtime::TerrainRecipe::parse(source.recipe).toJson());
  const runtime::RegionalTerrainSampler sampler(config);
  const double x = config.originX + config.recipe.size.x * .4;
  const double z = config.originZ + config.recipe.size.y * .5;
  auto changed = config;
  for (auto &node : changed.recipe.graph["nodes"]) {
    if (node["type"] == "noise") {
      node["parameters"]["base_height"] =
          node["parameters"].value("base_height", 0.0) + 500.0;
    }
  }
  const runtime::RegionalTerrainSampler edited(changed);
  assert(edited.sampleHeight(x, z) > sampler.sampleHeight(x, z) + 499.0F);
}

void wrapperValidation() {
  nlohmann::json source{
      {"format_version", 1},
      {"terrain", "asset://terrain/test"},
      {"origin", {-20, 40}},
      {"sampling", {{"base_spacing", 2}, {"normal_spacing", 1}}}};
  const auto parsed = parseTerrainRegionAsset(*document(source));
  assert(parsed.terrain == "asset://terrain/test" && parsed.originX == -20);
  const auto reject = [](const auto &value) {
    bool failed = false;
    try {
      (void)parseTerrainRegionAsset(*document(value));
    } catch (const std::invalid_argument &) {
      failed = true;
    }
    assert(failed);
  };
  auto layered = source;
  layered["streaming"] = {{"vegetation_radius", 256},
                          {"vegetation_canopy_radius", 3072},
                          {"vegetation_canopy_cell_samples", 512}};
  const auto tiers = parseTerrainRegionAsset(*document(layered));
  assert(tiers.streaming.vegetationRadius == 256);
  assert(tiers.streaming.vegetationCanopyRadius == 3072);
  assert(tiers.streaming.vegetationCanopyCellSamples == 512);
  layered["streaming"]["vegetation_canopy_radius"] = -1;
  reject(layered);
  layered["streaming"]["vegetation_canopy_radius"] = 100;
  layered["streaming"]["vegetation_canopy_cell_samples"] = 0;
  reject(layered);
  auto invalid = source;
  invalid["sampling"]["base_spacing"] = 0;
  reject(invalid);
  invalid = source;
  invalid["layers"] = nlohmann::json::array();
  reject(invalid);
  invalid = source;
  invalid.erase("terrain");
  reject(invalid);
  invalid = source;
  invalid["origin"] = {1};
  reject(invalid);
  invalid = source;
  invalid["format_version"] = 2;
  reject(invalid);
  AssetRegistry registry;
  registry.assets.push_back({.id = "asset://terrain/test", .type = "Material"});
  assert(hasErrors(inspectDataAssetContent("terrain_region", *document(source),
                                           registry, "asset://region")
                       .diagnostics));
  registry.assets.front().type = "Terrain";
  const auto content = inspectDataAssetContent(
      "terrain_region", *document(source), registry, "asset://region");
  assert(!hasErrors(content.diagnostics));
  assert(content.dependencies ==
         std::vector<std::string>{"asset://terrain/test"});
}
void alpineRiverStaysInsideItsBanks() {
  const auto registry =
      loadAssetRegistry(DEMI_SOURCE_DIR "/examples/terrain_3d");
  const auto config =
      loadTerrainRegionSource(registry, "asset://terrain/regions/alpine");
  const runtime::RegionalTerrainSampler sampler(config);
  for (const auto &node : config.recipe.graph.at("nodes")) {
    if (node.at("id") != "stream") {
      continue;
    }
    const auto &parameters = node.at("parameters");
    assert(parameters.at("river_surface_mode") == "follow_bed");
    const auto &path = parameters.at("river_path");
    const float depth = parameters.at("river_depth");
    for (std::size_t index = 1; index < path.size(); ++index) {
      const auto &previous = path[index - 1];
      const auto &current = path[index];
      assert(current[1].get<float>() < previous[1].get<float>());
      for (int step = 0; step <= 32; ++step) {
        const double fraction = step / 32.0;
        const double x = std::lerp(previous[0].get<double>(),
                                   current[0].get<double>(), fraction);
        const double z = std::lerp(previous[2].get<double>(),
                                   current[2].get<double>(), fraction);
        const double surface = std::lerp(previous[1].get<double>(),
                                         current[1].get<double>(), fraction) +
                               depth;
        const float ground =
            sampler.sampleHeight(x + config.originX, z + config.originZ);
        assert(surface < ground - .25);
      }
    }
    return;
  }
  assert(false && "Alpine river is missing");
}
} // namespace
int main() {
  wrapperValidation();
  authoredGraphReferences();
  alpineRiverStaysInsideItsBanks();
  std::cout << "Regional terrain asset checks passed\n";
}
