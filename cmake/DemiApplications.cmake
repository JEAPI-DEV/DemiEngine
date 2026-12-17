# Android runtime entry point and host development tools.
if(ANDROID)
  add_library(demi_android SHARED src/android/main.cpp)
  target_link_libraries(demi_android PRIVATE demi-runtime-lib SDL3::SDL3-static)
  target_link_libraries(demi_android PRIVATE android log OpenSLES EGL GLESv2)
else()
  add_library(demi-cli-support STATIC
    src/cli/LuaStubExport.cpp
    src/cli/build/BuildService.cpp
    src/cli/build/LinuxPackaging.cpp
    src/cli/build/LinuxNeuralRuntime.cpp
    src/cli/build/PackageContentAudit.cpp
    src/cli/doctor/DoctorService.cpp
    src/cli/project/ProjectDiscovery.cpp
    src/cli/project/ProjectTemplates.cpp
    src/cli/package/PackageCommands.cpp
    src/demi/runtime/scripting/PackageTestRunner.cpp
    src/demi/packages/PackageResolver.cpp
    src/demi/packages/PackageArchive.cpp
    src/demi/packages/PackageRegistry.cpp
    src/demi/packages/PackageInstaller.cpp)
  target_include_directories(demi-cli-support PUBLIC src PRIVATE ${lua_SOURCE_DIR})
  configure_file(cmake/DemiNeuralRuntimeConfig.h.in
    generated/DemiNeuralRuntimeConfig.h @ONLY)
  target_include_directories(demi-cli-support PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
  target_compile_features(demi-cli-support PUBLIC cxx_std_20)
  target_link_libraries(demi-cli-support PUBLIC demi-core CURL::libcurl
    mbedcrypto CLI11::CLI11)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(demi-cli-support PRIVATE -Wall -Wextra -Wpedantic)
  endif()

  add_executable(demi
    src/cli/LearningCommands.cpp
    src/cli/AssetCommands.cpp
    src/cli/BuildCommands.cpp
    src/cli/CapabilityCommands.cpp
    src/cli/CookCommands.cpp
    src/cli/HudCommands.cpp
    src/cli/RuntimeCommands.cpp
    src/cli/SceneCompositionCommands.cpp
    src/cli/TestCommands.cpp
    src/cli/TerrainCommands.cpp
    src/cli/TerrainCompactCommand.cpp
    src/cli/main.cpp
  )
  target_link_libraries(demi PRIVATE demi-core demi-cli-support demi-runtime-lib)
  target_compile_definitions(demi PRIVATE DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  if(NOT DEMI_HOST_SHADERC)
    add_dependencies(demi shaderc)
  endif()

  add_executable(demi-server
    src/cli/LearningCommands.cpp
    src/cli/AssetCommands.cpp
    src/cli/BuildCommands.cpp
    src/cli/CapabilityCommands.cpp
    src/cli/CookCommands.cpp
    src/cli/HudCommands.cpp
    src/cli/RuntimeCommands.cpp
    src/cli/SceneCompositionCommands.cpp
    src/cli/TestCommands.cpp
    src/cli/TerrainCommands.cpp
    src/cli/TerrainCompactCommand.cpp
    src/cli/main.cpp
  )
  target_link_libraries(demi-server PRIVATE demi-core demi-cli-support demi-server-runtime-lib)
  target_compile_definitions(demi-server PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    DEMI_SERVER_CLI=1)
  if(NOT DEMI_HOST_SHADERC)
    add_dependencies(demi-server shaderc)
  endif()

  add_executable(demi-runtime src/runtime/main.cpp)
  target_link_libraries(demi-runtime PRIVATE demi-core demi-runtime-lib CLI11::CLI11)

  add_library(demi-editor-model STATIC
    src/editor/EditorTerrainAuthoring.cpp
    src/editor/EditorTerrainAssetDocument.cpp
    src/editor/EditorTerrainGraphDocument.cpp
    src/editor/EditorTerrainRuntime.cpp
    src/editor/EditorTerrainPicking.cpp
    src/editor/EditorAssetGroupDocument.cpp
    src/editor/EditorAssetDrop.cpp
    src/editor/EditorAssetIndex.cpp
    src/editor/EditorProjectFolders.cpp
    src/editor/EditorDocumentStore.cpp
    src/editor/EditorDiagnosticsModel.cpp
    src/editor/EditorDockingState.cpp
    src/editor/EditorGpuTiming.cpp
    src/editor/EditorInspectorModel.cpp
    src/editor/EditorModuleCatalog.cpp
    src/editor/EditorHudHierarchy.cpp
    src/editor/EditorHierarchyIndex.cpp
    src/editor/EditorHudDocument.cpp
    src/editor/EditorHudHierarchyCommands.cpp
    src/editor/EditorHudPrefabOverrides.cpp
    src/editor/EditorHudPreviewState.cpp
    src/editor/EditorHudFlowPlacement.cpp
    src/editor/EditorHudCanvas.cpp
    src/editor/EditorIsoGridCell.cpp
    src/editor/EditorIsoGridCellDocument.cpp
    src/editor/EditorIsoScene2D.cpp
    src/editor/EditorJsonDocument.cpp
    src/editor/EditorSourceIndex.cpp
    src/editor/EditorLuaComponentMetadata.cpp
    src/editor/EditorPlaySession.cpp
    src/editor/EditorProfilerModel.cpp
    src/editor/EditorProjectDocument.cpp
    src/editor/EditorProjectOperations.cpp
    src/editor/EditorPreferencesStore.cpp
    src/editor/EditorCommands.cpp
    src/editor/EditorKeyBindings.cpp
    src/editor/EditorClipboard.cpp
    src/editor/EditorAuthoringClipboard.cpp
    src/editor/EditorWorkspaceClipboard.cpp
    src/editor/EditorDocumentSessions.cpp
    src/editor/EditorRecoveryStore.cpp
    src/editor/EditorSceneCommand.cpp
    src/editor/EditorSceneDocument.cpp
    src/editor/EditorPrefabComponentCommands.cpp
    src/editor/EditorPrefabPlacement.cpp
    src/editor/EditorSceneDomain.cpp
    src/editor/EditorSceneJson.cpp
    src/editor/EditorEntityHierarchy.cpp
    src/editor/EditorScenePreview.cpp
    src/editor/EditorSourceCreation.cpp
    src/editor/EditorPrefabAuthoring.cpp
    src/editor/EditorPrefabConversion.cpp
    src/editor/EditorPrefabUnpack.cpp
    src/editor/EditorTerrainScatterPromotion.cpp
    src/editor/EditorEntityBounds3D.cpp
    src/editor/EditorCodeEditor.cpp
    src/editor/EditorSceneView2DState.cpp
    src/editor/EditorSceneViewState.cpp
    src/editor/EditorSpecializedDocument.cpp
    src/editor/EditorSpecializedValidation.cpp
    src/editor/EditorViewportOverlay2D.cpp
    src/editor/EditorViewportProjection.cpp
    src/editor/EditorViewportProjection2D.cpp
    src/editor/EditorViewportTool.cpp
    src/editor/EditorViewportTool2D.cpp
    src/editor/EditorWorkspace.cpp
    src/editor/EditorWorkspaceComponents.cpp
    src/editor/EditorWorkspacePrefab.cpp
    src/editor/EditorCameraAlignment.cpp
    src/editor/EditorWorkspaceLayout.cpp
    src/editor/EditorWorkspaceAssets.cpp
    src/editor/EditorWorkspaceTerrainAsset.cpp)
  target_include_directories(demi-editor-model PUBLIC src)
  target_compile_features(demi-editor-model PUBLIC cxx_std_20)
  target_link_libraries(demi-editor-model PUBLIC demi-core PRIVATE
    demi-cli-support demi-runtime-lib)

  set(DEMI_IMGUI_DOCKING_OVERLAY
    "${CMAKE_BINARY_DIR}/generated/imgui-docking/include")
  file(MAKE_DIRECTORY "${DEMI_IMGUI_DOCKING_OVERLAY}/dear-imgui")
  file(GENERATE
    OUTPUT "${DEMI_IMGUI_DOCKING_OVERLAY}/dear-imgui/imgui.h"
    CONTENT "#include \"${imgui_docking_SOURCE_DIR}/imgui.h\"\n")
  file(GENERATE
    OUTPUT "${DEMI_IMGUI_DOCKING_OVERLAY}/dear-imgui/imgui_internal.h"
    CONTENT "#include \"${imgui_docking_SOURCE_DIR}/imgui_internal.h\"\n")

  add_library(demi-editor-ui STATIC
    "${imnodes_SOURCE_DIR}/imnodes.cpp"
    src/editor/EditorMaterialPropertiesControl.cpp
    src/editor/EditorColorControl.cpp
    src/editor/EditorTerrainInspector.cpp
    src/editor/EditorTerrainGraphSettings.cpp
    src/editor/EditorTerrainPresetsPanel.cpp
    src/editor/EditorTerrainGraphPanel.cpp
    src/editor/EditorTerrainGraphPorts.cpp
    src/editor/EditorGraphCanvasView.cpp
    src/editor/EditorGraphCanvasScale.cpp
    src/editor/EditorShortcutInput.cpp
    src/editor/EditorShortcutSettings.cpp
    src/editor/EditorShellCommands.cpp
    src/editor/EditorShellViews.cpp
    src/editor/EditorFontLoader.cpp
    src/editor/EditorInputOwnership.cpp
    src/editor/EditorAboutPanel.cpp
    src/editor/EditorAnimationMachinePanel.cpp
    src/editor/EditorAssetDialogs.cpp
    src/editor/EditorAssetsPanel.cpp
    src/editor/EditorRunPanel.cpp
    src/editor/EditorBuildPanel.cpp
    src/editor/EditorChrome.cpp
    src/editor/EditorConflictPanel.cpp
    src/editor/EditorConsolePanel.cpp
    src/editor/EditorProfilerOverview.cpp
    src/editor/EditorProfilerCapture.cpp
    src/editor/EditorDebugPanel.cpp
    src/editor/EditorDockingWorkspace.cpp
    src/editor/EditorGameRenderer.cpp
    src/editor/EditorGameRendererPreparation.cpp
    src/editor/EditorGameViewPanel.cpp
    src/editor/EditorHierarchyPanel.cpp
    src/editor/EditorHudNodeInspector.cpp
    src/editor/EditorHudColorEncoding.cpp
    src/editor/EditorImGuiInput.cpp
    src/editor/EditorInspectorPanel.cpp
    src/editor/EditorModulesPanel.cpp
    src/editor/EditorPaletteCard.cpp
    src/editor/EditorStructuredValue.cpp
    src/editor/EditorIsoGridInspector.cpp
    src/editor/EditorJsonInspector.cpp
    src/editor/EditorPanelStyle.cpp
    src/editor/EditorProjectPanel.cpp
    src/editor/EditorShell.cpp
    src/editor/EditorSpecializedPanel.cpp
    src/editor/EditorAssetReferenceControl.cpp
    src/editor/EditorReferenceControl.cpp
    src/editor/EditorDataAssetControls.cpp
    src/editor/EditorMaterialControls.cpp
    src/editor/EditorStbRectPack.cpp
    src/editor/EditorTheme.cpp
    src/editor/EditorSettingsPanel.cpp
    src/editor/EditorToolbar.cpp
    src/editor/EditorUiHostBgfx.cpp
    src/editor/EditorViewportPanel.cpp
    src/editor/EditorViewportRenderer.cpp
    "${imgui_docking_SOURCE_DIR}/imgui.cpp"
    "${imgui_docking_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_docking_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_docking_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_docking_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp"
    "${bgfx_SOURCE_DIR}/bgfx/examples/common/imgui/imgui.cpp")
  target_include_directories(demi-editor-ui PUBLIC src PRIVATE
    "${imnodes_SOURCE_DIR}"
    "${DEMI_IMGUI_DOCKING_OVERLAY}"
    "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/examples/common/imgui"
    "${bgfx_SOURCE_DIR}/bgfx/examples/common"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty"
    "${bgfx_SOURCE_DIR}/bx/include")
  target_compile_features(demi-editor-ui PUBLIC cxx_std_20)
  # StbFontCompatibility owns stb's implementation for the bgfx bridge's
  # auxiliary fonts. Primary editor/runtime text uses our FreeType rasterizer.
  target_compile_definitions(demi-editor-ui PRIVATE
    USE_LOCAL_STB=0
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  target_link_libraries(demi-editor-ui PUBLIC demi-editor-model PRIVATE
    demi-runtime-lib demi-graphics-bgfx SDL3::SDL3-static bgfx bx)

  add_executable(demi-editor src/editor/main.cpp)
  target_link_libraries(demi-editor PRIVATE demi-editor-ui CLI11::CLI11)
  target_compile_definitions(demi-editor-ui PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    DEMI_EDITOR_BRANDING_PATH="${CMAKE_BINARY_DIR}/editor-assets/demi_engine.png")
  file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/editor-assets")
  configure_file("${CMAKE_SOURCE_DIR}/images/demi_engine.png"
    "${CMAKE_BINARY_DIR}/editor-assets/demi_engine.png" COPYONLY)
endif()
