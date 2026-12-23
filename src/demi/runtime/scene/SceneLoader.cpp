#include "demi/assets/TerrainRegionAsset.h"
#include "demi/runtime/scene/components/3dcomponents/Terrain3DComponent.h"
#include "demi/runtime/scene/SceneLoader.h"

#include "demi/assets/AssetRegistry.h"
#include "demi/assets/TerrainAsset.h"
#include "demi/diagnostics/Diagnostic.h"
#include "demi/runtime/network/NetworkContract.h"
#include "demi/runtime/physics/ColliderAsset3D.h"
#include "demi/runtime/scene/HudParser.h"
#include "demi/runtime/scene/ProjectParser.h"
#include "demi/runtime/scene/RuntimePrefabService.h"
#include "demi/runtime/scene/SceneEntityParser.h"
#include "demi/runtime/scene/SceneJson.h"
#include "demi/runtime/scene/Transform3DHierarchy.h"
#include "demi/runtime/scene/components/3dcomponents/ModelCollider3DComponent.h"
#include "demi/runtime/scene/composition/PrefabResolutionContext.h"
#include "demi/runtime/scene/composition/PrefabResolver.h"
#include "demi/runtime/terrain/TerrainWorld.h"
#include "demi/schema/Validation.h"

#include <algorithm>

namespace demi::runtime {

namespace {

[[nodiscard]] bool validateLoadPath(const std::filesystem::path &path,
                                    const char *label, std::string &error) {
  const ValidationSummary validation = validatePath(path);
  if (!hasErrors(validation.diagnostics)) {
    return true;
  }

  error = std::string(label) + " validation failed before runtime load";
  if (!path.empty()) {
    error += ": " + path.string();
  }
  return false;
}

[[nodiscard]] const SceneEntry *findSceneEntry(const ProjectData &project,
                                               const std::string &sceneId) {
  const auto scene =
      std::ranges::find_if(project.scenes, [&](const SceneEntry &entry) {
        return entry.id == sceneId;
      });
  return scene == project.scenes.end() ? nullptr : &*scene;
}

[[nodiscard]] std::optional<World>
buildSceneWorld(const ProjectData &project, const std::string &sceneId,
                const std::filesystem::path &scenePath,
                const scene_loading::Json &sceneJson, std::string &error,
                bool compileFractures = true,
                RuntimePrefabService *prefabs = nullptr,
                const AssetRegistry *registry = nullptr) {
  std::optional<RuntimePrefabService::PreparationBatch> preparation;
  std::unique_ptr<composition::PrefabResolutionContext> ownedResolution;
  composition::PrefabResolutionContext *resolution = nullptr;
  if (prefabs != nullptr) {
    preparation.emplace(prefabs->beginPreparationBatch(registry));
    resolution = &preparation->resolutionContext();
  } else {
    ownedResolution =
        registry != nullptr
            ? std::make_unique<composition::PrefabResolutionContext>(*registry)
            : std::make_unique<composition::PrefabResolutionContext>();
    resolution = ownedResolution.get();
  }
  const composition::ExpansionResult expansion = composition::expandScene(
      scenePath, sceneJson, compileFractures, resolution);
  if (!expansion.document.has_value()) {
    error = expansion.diagnostics.empty()
                ? "Scene prefab expansion failed: " + scenePath.string()
                : expansion.diagnostics.front().message;
    return std::nullopt;
  }

  World world = scene_loading::parseSceneWorld(scenePath, *expansion.document);
  world.activeSceneId = sceneId;
  world.loadedSceneIds.insert(sceneId);
  const composition::PrefabOriginIndex prefabOrigins(sceneJson);
  for (Entity &entity : world.entities) {
    entity.sceneOwner = sceneId;
    if (const auto origin = prefabOrigins.find(entity.id)) {
      entity.prefabInstance = origin->instanceId;
      entity.prefabLocalId = origin->localEntityId;
    }
  }
  if (registry) {
    for (auto &entity : world.entities) {
      auto *terrain = entity.component<Terrain3DComponent>();
      if (!terrain || terrain->asset.empty()) { continue; }
      const auto *asset = findAsset(*registry, terrain->asset);
      if (asset && assets::isTerrainRegionAsset(*asset)) {
        try {
          terrain->region = std::make_shared<const TerrainRegionConfig>(
              assets::loadTerrainRegionSource(*registry, terrain->asset));
        } catch (const std::exception &failure) {
          error = "Terrain region " + terrain->asset + ": " + failure.what();
          return std::nullopt;
        }
      }
    }
  }
  TerrainInputResolver resolveInputs;
  TerrainFieldResolver resolveField;
  if (registry != nullptr)
    resolveInputs = [registry](const TerrainRecipe &recipe) {
      return resolveTerrainGenerationInputs(recipe, *registry);
    };
  if (registry != nullptr)
    resolveField = [registry](std::string_view assetId,
                              nlohmann::json &sourceRecipe) {
      return assets::loadTerrainAsset(*registry, assetId, &sourceRecipe);
    };
  if (!materializeTerrains(world, error, prefabs, resolveInputs, resolveField))
    return std::nullopt;
  if (prefabs) {
    const auto scatter = materializeTerrainScatter(world, prefabs, error);
    if (!error.empty())
      return std::nullopt;
    if (scatter.unresolved != 0) {
      error = "Terrain scenery could not be resolved while loading " + sceneId;
      return std::nullopt;
    }
  }
  if (const auto issues = validateTransform3DHierarchy(world);
      !issues.empty()) {
    const auto &issue = issues.front();
    error =
        issue.kind == Transform3DHierarchyIssueKind::Cycle
            ? "Transform3D hierarchy cycle includes entity: " + issue.entityId
            : "Transform3D parent was not found for " + issue.entityId + ": " +
                  issue.parentId;
    return std::nullopt;
  }
  world.debug = project.debug;
  const std::size_t layerCount =
      std::min<std::size_t>(project.physicsLayers2D.size(), 16);
  for (std::size_t index = 0; index < layerCount; ++index) {
    world.physicsCategoryBits[project.physicsLayers2D[index].name] =
        static_cast<std::uint16_t>(1U << index);
  }
  for (std::size_t index = 0; index < layerCount; ++index) {
    std::uint16_t mask = 0;
    for (const std::string &target :
         project.physicsLayers2D[index].collidesWith) {
      if (const auto found = world.physicsCategoryBits.find(target);
          found != world.physicsCategoryBits.end())
        mask = static_cast<std::uint16_t>(mask | found->second);
    }
    world.physicsMaskBits[project.physicsLayers2D[index].name] = mask;
  }
  if (const std::optional<std::string> hud =
          scene_loading::stringField(sceneJson, "hud")) {
    const std::filesystem::path hudPath = scenePath.parent_path() / *hud;
    if (!validateLoadPath(hudPath, "HUD", error)) {
      return std::nullopt;
    }
    scene_loading::loadHudFile(world, hudPath, error);
    if (!error.empty()) {
      return std::nullopt;
    }
  }
  for (ui::UiNode &node : world.ui.nodes)
    node.sceneOwner = sceneId;

  if (std::ranges::any_of(
          world.entities,
          [](const Entity &entity) {
            return entity.hasComponent<ModelCollider3DComponent>();
          })) {
    std::optional<AssetRegistry> ownedRegistry;
    if (registry == nullptr) {
      ownedRegistry.emplace(loadAssetRegistry(project.projectDirectory));
      registry = &*ownedRegistry;
    }
    if (!resolveColliderAssets3D(world, *registry, error))
      return std::nullopt;
  }

  return world;
}

} // namespace

std::optional<LoadedProject>
loadProject(const std::filesystem::path &projectPath, std::string &error,
            const AssetRegistry *registry) {
  if (!validateLoadPath(projectPath, "Project", error)) {
    return std::nullopt;
  }

  const std::optional<scene_loading::Json> projectJson =
      scene_loading::readJsonFile(projectPath, error);
  if (!projectJson.has_value()) {
    return std::nullopt;
  }

  std::optional<ProjectData> project =
      scene_loading::parseProjectData(projectPath, *projectJson, error);
  if (!project.has_value()) {
    return std::nullopt;
  }

  if (findSceneEntry(*project, project->mainScene) == nullptr) {
    error = "main_scene does not match any scene entry: " + project->mainScene;
    return std::nullopt;
  }

  std::optional<AssetRegistry> ownedRegistry;
  if (registry == nullptr) {
    ownedRegistry.emplace(loadAssetRegistry(project->projectDirectory));
    registry = &*ownedRegistry;
  }
  std::optional<World> world =
      loadScene(*project, project->mainScene, error, nullptr, registry);
  if (!world.has_value()) {
    return std::nullopt;
  }

  if (!project->networkContract.empty()) {
    const NetworkContractLoadResult contract =
        loadNetworkContract(*registry, project->networkContract);
    if (!contract.contract.has_value()) {
      error = contract.diagnostics.empty()
                  ? "Network contract could not be loaded."
                  : contract.diagnostics.front().code + ": " +
                        contract.diagnostics.front().message;
      return std::nullopt;
    }
  }
  return LoadedProject{.project = *project, .world = std::move(*world)};
}

std::optional<World> loadScene(const ProjectData &project,
                               const std::string &sceneId, std::string &error,
                               RuntimePrefabService *prefabs,
                               const AssetRegistry *registry) {
  const SceneEntry *scene = findSceneEntry(project, sceneId);
  if (scene == nullptr) {
    error = "No scene registered with id: " + sceneId;
    return std::nullopt;
  }

  const std::filesystem::path scenePath =
      project.projectDirectory / scene->path;
  if (!validateLoadPath(scenePath, "Scene", error)) {
    return std::nullopt;
  }

  const std::optional<scene_loading::Json> sceneJson =
      scene_loading::readJsonFile(scenePath, error);
  if (!sceneJson.has_value()) {
    return std::nullopt;
  }

  std::optional<AssetRegistry> ownedRegistry;
  if (registry == nullptr) {
    ownedRegistry.emplace(loadAssetRegistry(project.projectDirectory));
    registry = &*ownedRegistry;
  }
  return buildSceneWorld(project, sceneId, scenePath, *sceneJson, error, true,
                         prefabs, registry);
}

std::optional<World> loadSceneDocument(const ProjectData &project,
                                       const std::string &sceneId,
                                       const nlohmann::json &document,
                                       std::string &error,
                                       bool compileFractures,
                                       RuntimePrefabService *prefabs,
                                       const AssetRegistry *registry) {
  const SceneEntry *scene = findSceneEntry(project, sceneId);
  if (scene == nullptr) {
    error = "No scene registered with id: " + sceneId;
    return std::nullopt;
  }

  const std::filesystem::path scenePath =
      project.projectDirectory / scene->path;
  std::optional<AssetRegistry> ownedRegistry;
  if (registry == nullptr) {
    ownedRegistry.emplace(loadAssetRegistry(project.projectDirectory));
    registry = &*ownedRegistry;
  }
  return buildSceneWorld(project, sceneId, scenePath, document, error,
                         compileFractures, prefabs, registry);
}

} // namespace demi::runtime
