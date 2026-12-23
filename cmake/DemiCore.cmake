# Engine data, asset, scene, UI, input, physics, and navigation foundations.
include(DemiTerrain)
# Reuse the pinned bgfx source bundle; geometry generation stays in assets.
add_library(demi-mesh-simplification STATIC
  "${bgfx_SOURCE_DIR}/bgfx/3rdparty/meshoptimizer/src/allocator.cpp"
  "${bgfx_SOURCE_DIR}/bgfx/3rdparty/meshoptimizer/src/simplifier.cpp")
set_target_properties(demi-mesh-simplification PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(demi-mesh-simplification PUBLIC
  "${bgfx_SOURCE_DIR}/bgfx/3rdparty/meshoptimizer/src")
add_library(demi-core STATIC
  src/demi/runtime/visibility/FogOfWar2D.cpp
  src/demi/graph/DependencyGraph.cpp
  src/demi/runtime/terrain/TerrainGraph.cpp
  src/demi/runtime/terrain/TerrainGraphRegistry.cpp
  src/demi/runtime/terrain/TerrainGraphExecutor.cpp
  src/demi/runtime/terrain/TerrainGraphNodeEvaluation.cpp
  src/demi/runtime/terrain/TerrainGraphSpatialMasks.cpp
  src/demi/runtime/terrain/TerrainGraphWater.cpp
  src/demi/runtime/terrain/TerrainGraphWaterAuthoring.cpp
  src/demi/runtime/terrain/TerrainGraphSedimentMasks.cpp
  src/demi/runtime/terrain/TerrainLandform.cpp
  src/demi/runtime/terrain/TerrainRecipe.cpp
  src/demi/runtime/terrain/TerrainBrushStroke.cpp
  src/demi/runtime/terrain/TerrainBrushBounds.cpp
  src/demi/runtime/terrain/TerrainSeed.cpp
  src/demi/runtime/terrain/TerrainBiomeRules.cpp
  src/demi/runtime/terrain/TerrainGenerator.cpp
  src/demi/runtime/terrain/TerrainEvaluation.cpp
  src/demi/runtime/terrain/RegionalTerrainMorphField.cpp
  src/demi/runtime/terrain/RegionalTerrainCover.cpp
  src/demi/runtime/terrain/RegionalTerrainSampler.cpp
  src/demi/runtime/terrain/TerrainUpdate.cpp
  src/demi/runtime/terrain/TerrainPatch.cpp
  src/demi/runtime/terrain/TerrainGenerationCache.cpp
  src/demi/runtime/terrain/TerrainPalette.cpp
  src/demi/runtime/terrain/TerrainPreset.cpp
  src/demi/runtime/terrain/TerrainPresetLibrary.cpp
  src/demi/runtime/terrain/TerrainGeneration.cpp
  src/demi/runtime/terrain/TerrainPipeline.cpp
  src/demi/runtime/terrain/TerrainDrainage.cpp
  src/demi/runtime/terrain/TerrainDrainageRoute.cpp
  src/demi/runtime/terrain/TerrainErosion.cpp
  # Scene-facing prepared-water queries are shared by rendering and gameplay;
  # they must not depend on the application/runtime composition library.
  src/demi/runtime/terrain/TerrainWaterRuntime.cpp
  src/demi/runtime/terrain/TerrainWaterDiagnostics.cpp
  src/demi/runtime/terrain/TerrainScatterConstraints.cpp
  src/demi/runtime/terrain/TerrainMaskBuilder.cpp
  src/demi/runtime/terrain/TerrainSurfaceMaterials.cpp
  src/demi/runtime/terrain/TerrainSurfaceSediment.cpp
  src/demi/runtime/terrain/TerrainMaterialLayers.cpp
  src/demi/runtime/terrain/TerrainScatterLayout.cpp
  src/demi/runtime/terrain/TerrainCook.cpp
  src/demi/runtime/terrain/TerrainCookFormat.cpp
  src/demi/runtime/terrain/TerrainCookNode.cpp
  src/demi/runtime/terrain/TerrainVegetationResidency.cpp
  src/demi/runtime/terrain/TerrainScatter.cpp
  src/demi/runtime/terrain/TerrainLod.cpp
  src/demi/runtime/terrain/TerrainLodResidency.cpp
  src/demi/runtime/terrain/TerrainRenderLod.cpp
  src/demi/runtime/terrain/TerrainMaterialSections.cpp
  src/demi/runtime/terrain/TerrainLodGeometry.cpp
  src/demi/runtime/terrain/TerrainGeometryUv.cpp
  src/demi/runtime/terrain/TerrainStreaming.cpp
  src/demi/runtime/terrain/TerrainLodBiomes.cpp
  src/demi/runtime/simulation/DeterministicRandom.cpp
  # Shared instrumentation must be usable without linking the application loop.
  src/demi/runtime/profiling/RuntimeProfiler.cpp
  src/demi/runtime/profiling/ProcessResourceSampler.cpp
  src/demi/runtime/math/VectorMath.cpp
  src/demi/runtime/camera/Camera3DMath.cpp
  src/demi/runtime/ui/FontRasterizer.cpp
  src/demi/runtime/geometry/MeshDeformation3D.cpp
  src/demi/runtime/geometry/MeshRefinement3D.cpp
  src/demi/runtime/geometry/MeshImpact3D.cpp
  src/demi/capabilities/CapabilityManifest.cpp
  src/demi/capabilities/PlatformCapabilities.cpp
  src/demi/assets/NeuralModelAsset.cpp
  src/demi/assets/AssetRegistry.cpp
  src/demi/assets/FontAssetSettings.cpp
  src/demi/assets/AssetHash.cpp
  src/demi/assets/DataAsset.cpp
  src/demi/assets/DataAssetContent.cpp
  src/demi/assets/DataDocument.cpp
  src/demi/assets/YamlDataDocument.cpp
  src/demi/assets/ColliderAssetGenerator.cpp
  src/demi/assets/ColliderShapeAsset.cpp
  src/demi/assets/ColliderFractureGraph.cpp
  src/demi/assets/ConvexFracture.cpp
  src/demi/assets/FracturePrefab.cpp
  src/demi/assets/FractureAuthoring.cpp
  src/demi/assets/MasonryGeneration.cpp
  src/demi/schema/DestructionValidation.cpp
  src/demi/schema/PrefabPlacementValidation.cpp
  src/demi/assets/ModelImportProfile.cpp
  src/demi/assets/ModelLodGenerator.cpp
  src/demi/assets/ModelLodPublication.cpp
  src/demi/assets/ModelLodSimplifier.cpp
  src/demi/assets/ModelLodGltfWriter.cpp
  src/demi/assets/ModelInspector.cpp
  src/demi/assets/SceneBudget3D.cpp
  src/demi/assets/GltfDocument.cpp
  src/demi/assets/GltfGeometry.cpp
  src/demi/assets/GltfSkinnedModel.cpp
  src/demi/assets/GltfMaterials.cpp
  src/demi/assets/AssetSourceFiles.cpp
  src/demi/assets/DataValueRead.cpp
  src/demi/assets/MaterialSurface.cpp
  src/demi/assets/MaterialSet.cpp
  src/demi/assets/TerrainAssetValidation.cpp
  src/demi/assets/TerrainAssetCook.cpp
  src/demi/assets/TerrainRegionAsset.cpp
  src/demi/assets/TerrainAsset.cpp
  src/demi/assets/TerrainSurfaceReferences.cpp
  src/demi/assets/TerrainAssetSource.cpp
  src/demi/assets/TerrainAssetStorage.cpp
  src/demi/assets/TerrainAssetPayload.cpp
  src/demi/assets/TerrainAssetPayloadData.cpp
  src/demi/assets/TerrainPlacementCodec.cpp
  src/demi/assets/FoliageTileAsset.cpp
  src/demi/assets/AssetImporter.cpp
  src/demi/assets/AssetImporterRegistry.cpp
  src/demi/assets/AssetCookGraph.cpp
  src/demi/assets/AssetGroup.cpp
  src/demi/assets/GeneratedAtlasCooker.cpp
  src/demi/assets/PackageContent.cpp
  src/demi/assets/AssetPackage.cpp
  src/demi/assets/AssetCooker.cpp
  src/demi/assets/RenderAsset.cpp
  src/demi/runtime/physics/ColliderAsset3D.cpp
  src/demi/runtime/render/ParticleSimulation3D.cpp
  src/demi/runtime/concurrency/JobSystem.cpp
  src/demi/runtime/concurrency/AsyncCompletion.cpp
  src/demi/runtime/concurrency/AsyncWorkQueue.cpp
  src/demi/runtime/concurrency/AsyncWorkStrand.cpp
  src/demi/diagnostics/Diagnostic.cpp
  src/demi/filesystem/ProjectDiscovery.cpp
  src/demi/filesystem/AtomicTextFile.cpp
  src/demi/filesystem/ProjectPaths.cpp
  src/demi/filesystem/AuthoredJsonPatch.cpp
  src/demi/packages/SemanticVersion.cpp
  src/demi/runtime/scene/ProjectBuildSettings.cpp
  src/demi/runtime/scene/EntityPresets.cpp
  src/demi/runtime/scene/ProjectBuildValidation.cpp
  src/demi/packages/PackageManifest.cpp
  src/demi/packages/PackageHash.cpp
  src/demi/packages/PackageLock.cpp
  src/demi/schema/Validation.cpp
  src/demi/runtime/scene/composition/PrefabResolver.cpp
  src/demi/runtime/scene/composition/PrefabEntityIdentity.cpp
  src/demi/runtime/scene/composition/EntityHierarchy.cpp
  src/demi/runtime/ui/UiLayoutEngine.cpp
  src/demi/runtime/ui/HudLayoutReport.cpp
  src/demi/runtime/ui/TextLayoutEngine.cpp
  src/demi/runtime/ui/TextShaper.cpp
  src/demi/runtime/ui/TextEditingEngine.cpp
  src/demi/runtime/ui/RichTextParser.cpp
  src/demi/runtime/ui/UiMutationQueue.cpp
  src/demi/runtime/ui/UiVirtualCollection.cpp
  src/demi/runtime/ui/UiTweenSystem.cpp
  src/demi/runtime/ui/UiVariables.cpp
  src/demi/runtime/ui/UiLocalization.cpp
  src/demi/runtime/ui/UiAccessibilityTree.cpp
  src/demi/runtime/ui/UiAccessibilityActions.cpp
  src/demi/runtime/ui/UiAccessibilityBridge.cpp
  src/demi/runtime/ui/UiEvent.cpp
  src/demi/runtime/ui/UiEventQueue.cpp
  src/demi/runtime/ui/UiInteractionController.cpp
  src/demi/runtime/ui/UiDocumentParser.cpp
  src/demi/runtime/ui/UiImageSkin.cpp
  src/demi/runtime/ui/UiPrefabResolver.cpp
  src/demi/runtime/ui/UiPrefabOverrides.cpp
  src/demi/runtime/ui/UiPrefabHierarchy.cpp
  src/demi/runtime/ui/UiPresentation.cpp
  src/demi/runtime/ui/UiStateController.cpp
  src/demi/runtime/ui/UiActionController.cpp
  src/demi/runtime/input/InputActionResolver.cpp
  src/demi/runtime/input/GameplayInputService.cpp
  src/demi/runtime/input/InputRebinding.cpp
  src/demi/runtime/input/TouchGestureRecognizer.cpp
  src/demi/runtime/platform/ApplicationServices.cpp
  src/demi/runtime/platform/ApplicationPermissions.cpp
  src/demi/runtime/input/replay/InputReplay.cpp
  src/demi/runtime/input/InputActionParser.cpp
  src/demi/runtime/isometric/GridTypes.cpp
  src/demi/runtime/isometric/IsoGridMath.cpp
  src/demi/runtime/isometric/GridOccupancy.cpp
  src/demi/runtime/isometric/GridPathfinder.cpp
  src/demi/runtime/isometric/PlacementRules.cpp
  src/demi/runtime/isometric/IsoWorldQueries.cpp
  src/demi/runtime/destruction/CosmeticDebris3D.cpp
  src/demi/runtime/destruction/DetachedFragmentFade3D.cpp
  src/demi/runtime/isometric/IsoGridApi.cpp
  src/demi/runtime/navigation/NavigationGrid2D.cpp
  src/demi/runtime/network/NetworkContract.cpp
  src/demi/runtime/tilemap/TilemapAsset.cpp
  src/demi/runtime/physics/Box2DWorldState.cpp
  src/demi/runtime/physics/Box2DJoints2D.cpp
  ${DEMI_COMPONENT_MODEL_SOURCES}
)

target_include_directories(demi-core PUBLIC src "${DEMI_GENERATED_INCLUDE_DIR}")
target_include_directories(demi-core PRIVATE
  "${bgfx_SOURCE_DIR}/bgfx/3rdparty/cgltf"
  "${bgfx_SOURCE_DIR}/bgfx/3rdparty/stb")

target_compile_features(demi-core PUBLIC cxx_std_20)
target_link_libraries(demi-core PRIVATE demi-fastnoise demi-mesh-simplification demi-neural-model)
target_link_libraries(demi-core PUBLIC EnTT::EnTT demi-terrain-water nlohmann_json::nlohmann_json box2d
  utf8proc harfbuzz freetype SheenBidi::SheenBidi mbedcrypto bimg_decode bimg
  yaml-cpp::yaml-cpp)
if(WIN32)
  target_link_libraries(demi-core PRIVATE advapi32)
endif()
set(DEMI_HOST_SHADERC "" CACHE FILEPATH
  "Existing host shaderc executable to reuse instead of building shaderc")
if(NOT ANDROID)
  if(DEMI_HOST_SHADERC)
    target_compile_definitions(demi-core PRIVATE
      DEMI_SHADERC_PATH="${DEMI_HOST_SHADERC}")
  else()
    target_compile_definitions(demi-core PRIVATE
      DEMI_SHADERC_PATH="$<TARGET_FILE:shaderc>")
  endif()
  target_compile_definitions(demi-core PRIVATE
    DEMI_BGFX_SHADER_INCLUDE_DIR="${bgfx_SOURCE_DIR}/bgfx/src")
endif()
