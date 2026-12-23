# Native test executables. Test registration lives in dedicated modules.
add_executable(demi-component-storage-tests tests/component_storage_tests.cpp)
target_include_directories(demi-component-storage-tests PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_features(demi-component-storage-tests PRIVATE cxx_std_20)
target_link_libraries(demi-component-storage-tests PRIVATE demi-core)
add_executable(demi-entity-collection-tests tests/entity_collection_tests.cpp)
target_link_libraries(demi-entity-collection-tests PRIVATE demi-core)
  # Explicitly requested generation probe; not part of the default test build.
  add_executable(demi-terrain-generation-benchmark EXCLUDE_FROM_ALL
    scripts/benchmark_terrain_generation.cpp)
  target_link_libraries(demi-terrain-generation-benchmark PRIVATE demi-core)
  add_executable(demi-terrain-publication-benchmark EXCLUDE_FROM_ALL
    scripts/benchmark_terrain_publication.cpp)
  target_link_libraries(demi-terrain-publication-benchmark PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-scatter-benchmark EXCLUDE_FROM_ALL
    scripts/benchmark_terrain_scatter.cpp)
  target_link_libraries(demi-terrain-scatter-benchmark PRIVATE demi-core)
  add_executable(demi-editor-data-asset-creation-tests tests/editor_data_asset_creation_tests.cpp)
  target_link_libraries(demi-editor-data-asset-creation-tests PRIVATE demi-editor-model)
  add_executable(demi-editor-data-asset-controls-tests tests/editor_data_asset_controls_tests.cpp)
  target_link_libraries(demi-editor-data-asset-controls-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-data-asset-controls-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-data-asset-controls-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  add_executable(demi-editor-color-control-tests tests/editor_color_control_tests.cpp)
  target_link_libraries(demi-editor-color-control-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-color-control-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-color-control-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  add_executable(demi-editor-palette-card-tests tests/editor_palette_card_tests.cpp)
  target_link_libraries(demi-editor-palette-card-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-palette-card-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-palette-card-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  add_executable(demi-editor-value-history-tests tests/editor_value_history_tests.cpp)
  target_link_libraries(demi-editor-value-history-tests PRIVATE demi-editor-model)
  add_executable(demi-editor-render-view-tests tests/editor_render_view_tests.cpp)
  add_executable(demi-editor-document-sessions-tests tests/editor_document_sessions_tests.cpp)
  target_link_libraries(demi-editor-document-sessions-tests PRIVATE demi-editor-model)
  add_executable(demi-editor-docking-ui-tests tests/editor_docking_ui_tests.cpp)
  add_executable(demi-editor-console-docking-tests tests/editor_console_docking_tests.cpp)
  target_link_libraries(demi-editor-console-docking-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-console-docking-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-console-docking-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  target_link_libraries(demi-editor-docking-ui-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-docking-ui-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-docking-ui-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  target_link_libraries(demi-editor-render-view-tests PRIVATE demi-editor-model)
  add_executable(demi-editor-shell-docking-tests tests/editor_shell_docking_tests.cpp)
  target_link_libraries(demi-editor-shell-docking-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-shell-docking-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${imnodes_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-shell-docking-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  add_executable(demi-terrain-asset-world-tests tests/terrain_asset_world_tests.cpp)
  target_link_libraries(demi-terrain-asset-world-tests PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-asset-runtime-service-tests tests/terrain_asset_runtime_service_tests.cpp)
  target_link_libraries(demi-terrain-asset-runtime-service-tests PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-asset-tests tests/terrain_asset_tests.cpp)
  target_link_libraries(demi-terrain-asset-tests PRIVATE demi-core)
  add_executable(demi-foliage-tile-asset-tests tests/foliage_tile_asset_tests.cpp)
  target_link_libraries(demi-foliage-tile-asset-tests PRIVATE demi-core)
  add_executable(demi-prefab-origin-index-tests tests/prefab_origin_index_tests.cpp)
  target_link_libraries(demi-prefab-origin-index-tests PRIVATE demi-core)
  add_executable(demi-editor-game-authoring-tests tests/editor_game_authoring_tests.cpp)
  add_executable(demi-editor-authoring-clipboard-tests tests/editor_authoring_clipboard_tests.cpp)
  target_link_libraries(demi-editor-authoring-clipboard-tests PRIVATE demi-editor-model)
  target_link_libraries(demi-editor-game-authoring-tests PRIVATE demi-editor-model demi-cli-support)
  target_compile_definitions(demi-editor-game-authoring-tests PRIVATE DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-editor-hierarchy-reveal-tests tests/editor_hierarchy_reveal_tests.cpp)
  target_link_libraries(demi-editor-hierarchy-reveal-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-hierarchy-reveal-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-hierarchy-reveal-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  add_executable(demi-editor-hud-flow-placement-tests tests/editor_hud_flow_placement_tests.cpp)
  target_link_libraries(demi-editor-hud-flow-placement-tests PRIVATE demi-editor-model)
  add_executable(demi-editor-camera-alignment-tests tests/editor_camera_alignment_tests.cpp)
  target_link_libraries(demi-editor-camera-alignment-tests PRIVATE demi-editor-model)
  add_executable(demi-editor-prefab-conversion-tests tests/editor_prefab_conversion_tests.cpp)
  target_link_libraries(demi-editor-prefab-conversion-tests PRIVATE demi-editor-model)
  add_executable(demi-editor-prefab-authoring-tests tests/editor_prefab_authoring_tests.cpp)
  add_executable(demi-editor-prefab-components-tests tests/editor_prefab_components_tests.cpp)
  add_executable(demi-editor-structured-value-tests tests/editor_structured_value_tests.cpp)
  add_executable(demi-editor-reference-control-tests tests/editor_reference_control_tests.cpp)
  target_link_libraries(demi-editor-reference-control-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-reference-control-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-reference-control-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  add_executable(demi-editor-profiler-overview-tests tests/editor_profiler_overview_tests.cpp)
  target_link_libraries(demi-editor-profiler-overview-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-profiler-overview-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-profiler-overview-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  add_executable(demi-editor-drag-authoring-tests tests/editor_drag_authoring_tests.cpp)
  target_link_libraries(demi-editor-drag-authoring-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-drag-authoring-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-drag-authoring-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  add_executable(demi-editor-terrain-graph-ui-tests
    tests/editor_terrain_graph_ui_tests.cpp)
  add_executable(demi-editor-terrain-graph-settings-tests
    tests/editor_terrain_graph_settings_tests.cpp)
  target_link_libraries(demi-editor-terrain-graph-settings-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-terrain-graph-settings-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-terrain-graph-settings-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  target_link_libraries(demi-editor-terrain-graph-ui-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-terrain-graph-ui-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${imnodes_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-terrain-graph-ui-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  target_link_libraries(demi-editor-structured-value-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-structured-value-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-structured-value-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  target_link_libraries(demi-editor-prefab-components-tests PRIVATE demi-editor-ui)
  target_include_directories(demi-editor-prefab-components-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-prefab-components-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  target_link_libraries(demi-editor-prefab-authoring-tests PRIVATE demi-editor-model)
  add_executable(demi-editor-entity-bounds3d-tests tests/editor_entity_bounds3d_tests.cpp)
  target_link_libraries(demi-editor-entity-bounds3d-tests PRIVATE demi-editor-model)
  add_executable(demi-editor-dialog-layout-tests tests/editor_dialog_layout_tests.cpp)
  target_include_directories(demi-editor-dialog-layout-tests PRIVATE src)
  target_compile_features(demi-editor-dialog-layout-tests PRIVATE cxx_std_20)
  add_executable(demi-project-discovery-tests tests/project_discovery_tests.cpp)
  add_executable(demi-cosmetic-debris3d-tests tests/cosmetic_debris3d_tests.cpp)
  target_link_libraries(demi-cosmetic-debris3d-tests PRIVATE demi-runtime-lib)
  target_link_libraries(demi-project-discovery-tests PRIVATE demi-editor-model)
  add_executable(demi-fracture-prefab-tests tests/fracture_prefab_tests.cpp)
  add_executable(demi-prefab-template-cache-tests tests/prefab_template_cache_tests.cpp)
  target_link_libraries(demi-prefab-template-cache-tests PRIVATE demi-core)
  target_link_libraries(demi-fracture-prefab-tests PRIVATE demi-runtime-lib demi-editor-model)
  add_executable(demi-blast-family3d-tests tests/blast_family3d_tests.cpp)
  target_link_libraries(demi-blast-family3d-tests PRIVATE demi-destruction)
  add_executable(demi-fracture-asset-tests tests/fracture_asset_tests.cpp)
  target_link_libraries(demi-fracture-asset-tests PRIVATE demi-runtime-lib)
  add_executable(demi-destruction-world3d-tests tests/destruction_world3d_tests.cpp)
  target_link_libraries(demi-destruction-world3d-tests PRIVATE demi-runtime-lib)
  target_compile_definitions(demi-destruction-world3d-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-jolt-body-batch3d-tests tests/jolt_body_batch3d_tests.cpp)
  target_link_libraries(demi-jolt-body-batch3d-tests PRIVATE demi-runtime-lib Jolt)
  # Keep Jolt headers on the linked library's ABI while test assertions remain on.
  target_compile_definitions(demi-jolt-body-batch3d-tests PRIVATE
    $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:JPH_NO_DEBUG>)
  add_executable(demi-smoke-tests tests/smoke_tests.cpp)
  target_link_libraries(demi-smoke-tests PRIVATE demi-core)

  add_executable(demi-project-build-settings-tests
    tests/project_build_settings_tests.cpp)
  target_link_libraries(demi-project-build-settings-tests PRIVATE demi-core)

  add_executable(demi-application-permissions-tests
    tests/application_permissions_tests.cpp)
  target_link_libraries(demi-application-permissions-tests PRIVATE demi-core)

  add_executable(demi-project-templates-tests tests/project_templates_tests.cpp)
  target_link_libraries(demi-project-templates-tests PRIVATE demi-cli-support)
  target_compile_definitions(demi-project-templates-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-build-service-tests tests/build_service_tests.cpp)
  target_link_libraries(demi-build-service-tests PRIVATE demi-cli-support)
  add_executable(demi-editor-workspace-tests tests/editor_workspace_tests.cpp)
  add_executable(demi-editor-source-workflow-tests tests/editor_source_workflow_tests.cpp)
  target_link_libraries(demi-editor-source-workflow-tests PRIVATE demi-editor-model demi-runtime-lib)
  target_compile_definitions(demi-editor-source-workflow-tests PRIVATE DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  target_link_libraries(demi-editor-workspace-tests PRIVATE demi-editor-model)
  target_compile_definitions(demi-editor-workspace-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-editor-scene-view-state-tests
    tests/editor_scene_view_state_tests.cpp)
  target_link_libraries(demi-editor-scene-view-state-tests
    PRIVATE demi-editor-model)
  target_compile_definitions(demi-editor-scene-view-state-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-editor-2d-scene-view-tests
    tests/editor_2d_scene_view_tests.cpp)
  target_link_libraries(demi-editor-2d-scene-view-tests
    PRIVATE demi-editor-model)
  target_compile_definitions(demi-editor-2d-scene-view-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-editor-viewport-tool-tests
    tests/editor_viewport_tool_tests.cpp)
  target_link_libraries(demi-editor-viewport-tool-tests
    PRIVATE demi-editor-model)
  target_compile_definitions(demi-editor-viewport-tool-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-editor-scene-document-tests
    tests/editor_scene_document_tests.cpp)
  target_link_libraries(demi-editor-scene-document-tests
    PRIVATE demi-editor-model)
  add_executable(demi-editor-scene-commands-tests
    tests/editor_scene_commands_tests.cpp)
  target_link_libraries(demi-editor-scene-commands-tests
    PRIVATE demi-editor-model)
  add_executable(demi-editor-authoring-workflow-tests
    tests/editor_authoring_workflow_tests.cpp)
  target_link_libraries(demi-editor-authoring-workflow-tests
    PRIVATE demi-editor-model)
  add_executable(demi-editor-inspector-model-tests
    tests/editor_inspector_model_tests.cpp)
  target_link_libraries(demi-editor-inspector-model-tests
    PRIVATE demi-editor-model)
  add_executable(demi-editor-entity-hierarchy-tests
    tests/editor_entity_hierarchy_tests.cpp)
  target_link_libraries(demi-editor-entity-hierarchy-tests PRIVATE demi-editor-model)
  add_executable(demi-editor-hud-hierarchy-tests
    tests/editor_hud_hierarchy_tests.cpp)
  target_link_libraries(demi-editor-hud-hierarchy-tests
    PRIVATE demi-editor-model)
  target_compile_definitions(demi-editor-hud-hierarchy-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-editor-hud-document-tests
    tests/editor_hud_document_tests.cpp)
  target_link_libraries(demi-editor-hud-document-tests
    PRIVATE demi-editor-model)
  add_executable(demi-editor-imgui-input-tests
    tests/editor_imgui_input_tests.cpp)
  target_include_directories(demi-editor-imgui-input-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}"
    "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/examples/common/imgui"
    "${bgfx_SOURCE_DIR}/bgfx/examples/common"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty"
    "${bgfx_SOURCE_DIR}/bgfx/include")
  target_compile_definitions(demi-editor-imgui-input-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  target_link_libraries(demi-editor-imgui-input-tests PRIVATE demi-editor-ui)
  add_executable(demi-variable-font-tests tests/variable_font_tests.cpp)
  target_link_libraries(demi-variable-font-tests PRIVATE demi-editor-ui demi-graphics-bgfx)
  target_include_directories(demi-variable-font-tests PRIVATE "${imgui_docking_SOURCE_DIR}")
  target_compile_definitions(demi-variable-font-tests PRIVATE DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  add_executable(demi-editor-diagnostics-profiler-tests
    tests/editor_diagnostics_profiler_tests.cpp)
  target_link_libraries(demi-editor-diagnostics-profiler-tests
    PRIVATE demi-editor-model)
  add_executable(demi-editor-recovery-preferences-tests
    tests/editor_recovery_preferences_tests.cpp)
  target_link_libraries(demi-editor-recovery-preferences-tests
    PRIVATE demi-editor-model)
  target_compile_definitions(demi-editor-recovery-preferences-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-editor-workspace-layout-tests
    tests/editor_workspace_layout_tests.cpp)
  target_link_libraries(demi-editor-workspace-layout-tests
    PRIVATE demi-editor-model)
  add_executable(demi-editor-docking-state-tests
    tests/editor_docking_state_tests.cpp)
  target_link_libraries(demi-editor-docking-state-tests
    PRIVATE demi-editor-model)
  add_executable(demi-editor-docking-workspace-tests
    tests/editor_docking_workspace_tests.cpp)
  target_include_directories(demi-editor-docking-workspace-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}"
    "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-docking-workspace-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  target_link_libraries(demi-editor-docking-workspace-tests
    PRIVATE demi-editor-ui)
  add_executable(demi-editor-lua-component-metadata-tests
    tests/editor_lua_component_metadata_tests.cpp)
  target_link_libraries(demi-editor-lua-component-metadata-tests
    PRIVATE demi-editor-model)
  target_compile_definitions(demi-editor-lua-component-metadata-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-authored-json-patch-tests
    tests/authored_json_patch_tests.cpp)
  target_link_libraries(demi-authored-json-patch-tests
    PRIVATE demi-editor-model demi-runtime-lib)
  add_executable(demi-editor-release-workflow-tests
    tests/editor_release_workflow_tests.cpp)
  target_link_libraries(demi-editor-release-workflow-tests
    PRIVATE demi-editor-model demi-cli-support)
  target_compile_definitions(demi-editor-release-workflow-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    DEMI_RUNTIME_PATH="$<TARGET_FILE:demi-runtime>")
  add_dependencies(demi-editor-release-workflow-tests demi-runtime)
  add_executable(demi-editor-android-packaging-tests
    tests/editor_android_packaging_tests.cpp)
  target_link_libraries(demi-editor-android-packaging-tests
    PRIVATE demi-editor-model demi-cli-support)
  target_compile_definitions(demi-editor-android-packaging-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-editor-play-session-tests
    tests/editor_play_session_tests.cpp)
  target_link_libraries(demi-editor-play-session-tests PRIVATE demi-editor-model)
  target_compile_definitions(demi-editor-play-session-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-editor-project-document-tests
    tests/editor_project_document_tests.cpp)
  target_link_libraries(demi-editor-project-document-tests
    PRIVATE demi-editor-model)
  add_executable(demi-editor-asset-workflow-tests
    tests/editor_asset_workflow_tests.cpp)
  add_executable(demi-editor-folder-dialog-tests tests/editor_folder_dialog_tests.cpp)
  target_include_directories(demi-editor-folder-dialog-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}"
    "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-folder-dialog-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h")
  target_link_libraries(demi-editor-folder-dialog-tests PRIVATE demi-editor-ui)
  add_executable(demi-editor-settings-layout-tests tests/editor_settings_layout_tests.cpp)
  target_include_directories(demi-editor-settings-layout-tests PRIVATE
    "${DEMI_IMGUI_DOCKING_OVERLAY}" "${imgui_docking_SOURCE_DIR}"
    "${bgfx_SOURCE_DIR}/bgfx/3rdparty/dear-imgui" "${bgfx_SOURCE_DIR}/bgfx/3rdparty")
  target_compile_definitions(demi-editor-settings-layout-tests PRIVATE
    IMGUI_USER_CONFIG="${CMAKE_SOURCE_DIR}/src/editor/EditorImGuiConfig.h"
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  target_link_libraries(demi-editor-settings-layout-tests PRIVATE demi-editor-ui)
  target_link_libraries(demi-editor-asset-workflow-tests
    PRIVATE demi-editor-model)
  add_executable(demi-editor-asset-drop-tests
    tests/editor_asset_drop_tests.cpp)
  target_link_libraries(demi-editor-asset-drop-tests
    PRIVATE demi-editor-model)
  add_executable(demi-editor-specialized-document-tests
    tests/editor_specialized_document_tests.cpp)
  target_link_libraries(demi-editor-specialized-document-tests
    PRIVATE demi-editor-model)
  add_executable(demi-editor-asset-group-document-tests
    tests/editor_asset_group_document_tests.cpp)
  target_link_libraries(demi-editor-asset-group-document-tests
    PRIVATE demi-editor-model)
  add_executable(demi-doctor-service-tests tests/doctor_service_tests.cpp)
  target_link_libraries(demi-doctor-service-tests PRIVATE demi-cli-support)
  target_compile_definitions(demi-doctor-service-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-package-manager-tests tests/package_manager_tests.cpp)
  target_link_libraries(demi-package-manager-tests PRIVATE demi-cli-support)
  add_executable(demi-project-watch-reload-tests
    tests/project_watch_reload_tests.cpp)
  target_link_libraries(demi-project-watch-reload-tests PRIVATE demi-runtime-lib)

  add_executable(demi-capability-manifest-tests
    tests/capability_manifest_tests.cpp)
  target_link_libraries(demi-capability-manifest-tests PRIVATE demi-core)
  add_executable(demi-runtime-object-model-tests
    tests/runtime_object_model_tests.cpp)
  target_link_libraries(demi-runtime-object-model-tests PRIVATE demi-core)
  add_executable(demi-world-command-buffer-benchmarks
    tests/world_command_buffer_benchmarks.cpp)
  target_link_libraries(demi-world-command-buffer-benchmarks PRIVATE demi-core)
  add_executable(demi-component-schema-tests tests/component_schema_tests.cpp)
  add_executable(demi-atomic-text-file-tests tests/atomic_text_file_tests.cpp)
  target_link_libraries(demi-atomic-text-file-tests PRIVATE demi-core)
  target_link_libraries(demi-component-schema-tests PRIVATE demi-core)
  target_compile_definitions(demi-component-schema-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-voxel-mesh-builder-tests tests/voxel_mesh_builder_tests.cpp)
  target_link_libraries(demi-voxel-mesh-builder-tests PRIVATE demi-core)
  add_executable(demi-entity-lookup-tests tests/entity_lookup_tests.cpp)
  target_link_libraries(demi-entity-lookup-tests PRIVATE demi-core)
  add_executable(demi-prefab-preparation-tests tests/prefab_preparation_tests.cpp)
  target_link_libraries(demi-prefab-preparation-tests PRIVATE demi-core)
  add_executable(demi-runtime-scene-prefab-tests
    tests/runtime_scene_prefab_tests.cpp)
  target_link_libraries(demi-runtime-scene-prefab-tests PRIVATE demi-runtime-lib)
  target_compile_definitions(demi-runtime-scene-prefab-tests
    PRIVATE DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-runtime-lifetime-failure-tests
    tests/runtime_lifetime_failure_tests.cpp)
  target_link_libraries(demi-runtime-lifetime-failure-tests
    PRIVATE demi-runtime-lib)
  target_compile_definitions(demi-runtime-lifetime-failure-tests
    PRIVATE DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-runtime-asset-service-tests
    tests/runtime_asset_service_tests.cpp)
  target_link_libraries(demi-runtime-asset-service-tests
    PRIVATE demi-runtime-lib)

  add_executable(demi-physics2d-tests tests/physics2d_tests.cpp)
  target_link_libraries(demi-physics2d-tests PRIVATE demi-runtime-lib)

  add_executable(demi-physics3d-tests tests/physics3d_tests.cpp)
  target_link_libraries(demi-physics3d-tests PRIVATE demi-runtime-lib)
  add_executable(demi-collider-shape-asset-tests tests/collider_shape_asset_tests.cpp)
  add_executable(demi-compound-collider-asset-tests tests/compound_collider_asset_tests.cpp)
  target_link_libraries(demi-compound-collider-asset-tests PRIVATE demi-runtime-lib)
  target_link_libraries(demi-collider-shape-asset-tests PRIVATE demi-runtime-lib)
  add_executable(demi-physics-contact-phases3d-tests
    tests/physics_contact_phases3d_tests.cpp)
  target_link_libraries(demi-physics-contact-phases3d-tests PRIVATE demi-runtime-lib)
  add_executable(demi-transform3d-hierarchy-tests
    tests/transform3d_hierarchy_tests.cpp)
  target_link_libraries(demi-transform3d-hierarchy-tests PRIVATE demi-core)
  add_executable(demi-validation-3d-tests tests/validation_3d_tests.cpp)
  target_link_libraries(demi-validation-3d-tests PRIVATE demi-core)
  add_executable(demi-render-phase6-tests tests/render_phase6_tests.cpp)
  target_link_libraries(demi-render-phase6-tests PRIVATE demi-runtime-lib)
  add_executable(demi-job-system-tests tests/job_system_tests.cpp)
  target_link_libraries(demi-job-system-tests PRIVATE demi-core)
  add_executable(demi-bgfx-graphics-device-tests
    tests/bgfx_graphics_device_tests.cpp)
  target_link_libraries(demi-bgfx-graphics-device-tests
    PRIVATE demi-graphics-bgfx)
  add_executable(demi-platform-input-tests tests/platform_input_tests.cpp)
  target_link_libraries(demi-platform-input-tests PRIVATE demi-runtime-lib)
  add_executable(demi-sdl-platform-host-tests
    tests/sdl_platform_host_tests.cpp)
  target_link_libraries(demi-sdl-platform-host-tests
    PRIVATE demi-runtime-lib SDL3::SDL3-static)
  add_executable(demi-resource-handle-tests tests/resource_handle_tests.cpp)
  target_link_libraries(demi-resource-handle-tests PRIVATE demi-graphics-bgfx)
  add_executable(demi-material-shader-link-tests tests/material_shader_link_tests.cpp)
  target_link_libraries(demi-material-shader-link-tests PRIVATE demi-graphics-bgfx)
  target_include_directories(demi-material-shader-link-tests PRIVATE "${DEMI_BGFX_BUILTIN_SHADER_DIR}")
  add_executable(demi-bgfx-gpu-resources-tests
    tests/bgfx_gpu_resources_tests.cpp)
  target_link_libraries(demi-bgfx-gpu-resources-tests
    PRIVATE demi-graphics-bgfx bgfx)
  add_executable(demi-quad-batch-tests tests/quad_batch_tests.cpp)
  target_link_libraries(demi-quad-batch-tests PRIVATE demi-graphics-bgfx)
  add_executable(demi-render-commands-tests tests/render_commands_tests.cpp)
  target_link_libraries(demi-render-commands-tests PRIVATE demi-render3d-bgfx bgfx)
  add_executable(demi-canvas2d-tests tests/canvas2d_tests.cpp)
  target_link_libraries(demi-canvas2d-tests PRIVATE demi-graphics-bgfx)
  add_executable(demi-font-atlas2d-tests tests/font_atlas2d_tests.cpp)
  target_link_libraries(demi-font-atlas2d-tests PRIVATE demi-graphics-bgfx)
  target_compile_definitions(demi-font-atlas2d-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-image-decoder2d-tests tests/image_decoder2d_tests.cpp)
  target_link_libraries(demi-image-decoder2d-tests PRIVATE demi-graphics-bgfx)
  target_compile_definitions(demi-image-decoder2d-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-ui-canvas-renderer-tests
    tests/ui_canvas_renderer_tests.cpp)
  target_link_libraries(demi-ui-canvas-renderer-tests PRIVATE demi-render2d-bgfx)
  add_executable(demi-color-packing2d-tests
    tests/color_packing2d_tests.cpp)
  target_link_libraries(demi-color-packing2d-tests PRIVATE demi-render2d-bgfx)
  add_executable(demi-collider-canvas-renderer-tests
    tests/collider_canvas_renderer_tests.cpp)
  target_link_libraries(demi-collider-canvas-renderer-tests
    PRIVATE demi-render2d-bgfx)
  add_executable(demi-texture-library2d-tests
    tests/texture_library2d_tests.cpp)
  target_link_libraries(demi-texture-library2d-tests PRIVATE demi-graphics-bgfx)
  add_executable(demi-sprite-canvas-renderer-tests
    tests/sprite_canvas_renderer_tests.cpp)
  target_link_libraries(demi-sprite-canvas-renderer-tests
    PRIVATE demi-render2d-bgfx)
  add_executable(demi-tilemap-canvas-renderer-tests
    tests/tilemap_canvas_renderer_tests.cpp)
  target_link_libraries(demi-tilemap-canvas-renderer-tests
    PRIVATE demi-render2d-bgfx)
  add_executable(demi-bgfx2d-effect-renderers-tests
    tests/bgfx2d_effect_renderers_tests.cpp)
  target_link_libraries(demi-bgfx2d-effect-renderers-tests
    PRIVATE demi-render2d-bgfx)
  add_executable(demi-debug-label-layout-tests
    tests/debug_label_layout_tests.cpp)
  target_link_libraries(demi-debug-label-layout-tests
    PRIVATE demi-render2d-bgfx)
  add_executable(demi-bgfx-renderer2d-tests tests/bgfx_renderer2d_tests.cpp)
  target_link_libraries(demi-bgfx-renderer2d-tests PRIVATE demi-runtime-lib)
  target_compile_definitions(demi-bgfx-renderer2d-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-material-library-tests tests/material_library_tests.cpp)
  target_link_libraries(demi-material-library-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-primitive-canvas3d-tests
    tests/primitive_canvas3d_tests.cpp)
  target_link_libraries(demi-primitive-canvas3d-tests
    PRIVATE demi-render3d-bgfx)
  add_executable(demi-debug-geometry3d-tests
    tests/debug_geometry3d_tests.cpp)
  target_link_libraries(demi-debug-geometry3d-tests
    PRIVATE demi-render3d-bgfx)
  add_executable(demi-gpu-mesh3d-tests tests/gpu_mesh3d_tests.cpp)
  add_executable(demi-gpu-skinning3d-tests tests/gpu_skinning3d_tests.cpp)
  add_executable(demi-bgfx-profile-callback-tests tests/bgfx_profile_callback_tests.cpp)
  target_link_libraries(demi-bgfx-profile-callback-tests PRIVATE demi-graphics-bgfx bgfx)
  target_link_libraries(demi-gpu-skinning3d-tests PRIVATE demi-render3d-bgfx)
  target_compile_definitions(demi-gpu-skinning3d-tests PRIVATE DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-mesh-deformation3d-tests tests/mesh_deformation3d_tests.cpp)
  target_link_libraries(demi-mesh-deformation3d-tests PRIVATE demi-render3d-bgfx)
  target_link_libraries(demi-gpu-mesh3d-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-mesh-geometry3d-tests tests/mesh_geometry3d_tests.cpp)
  target_link_libraries(demi-mesh-geometry3d-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-bgfx-renderer3d-tests tests/bgfx_renderer3d_tests.cpp)
  add_executable(demi-gpu-instance-compaction-benchmark tests/gpu_instance_compaction_benchmark.cpp)
  target_link_libraries(demi-gpu-instance-compaction-benchmark PRIVATE demi-render3d-bgfx)
  add_executable(demi-gpu-instance-compaction-tests tests/gpu_instance_compaction_tests.cpp)
  target_link_libraries(demi-gpu-instance-compaction-tests PRIVATE demi-render3d-bgfx demi-runtime-lib)
  add_executable(demi-foliage-voxel-gpu3d-tests tests/foliage_voxel_gpu3d_tests.cpp)
  target_link_libraries(demi-foliage-voxel-gpu3d-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-gpu-compute-gpu3d-tests tests/gpu_compute_gpu3d_tests.cpp)
  target_link_libraries(demi-gpu-compute-gpu3d-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-foliage-voxel3d-tests tests/foliage_voxel3d_tests.cpp)
  target_link_libraries(demi-foliage-voxel3d-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-post-process3d-tests tests/post_process3d_tests.cpp)
  target_link_libraries(demi-post-process3d-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-underwater-camera3d-tests tests/underwater_camera3d_tests.cpp)
  target_link_libraries(demi-underwater-camera3d-tests PRIVATE demi-render3d-bgfx demi-runtime-lib)
  add_executable(demi-opaque-scene-capture3d-tests tests/opaque_scene_capture3d_tests.cpp)
  target_link_libraries(demi-opaque-scene-capture3d-tests PRIVATE demi-render3d-bgfx demi-runtime-lib)
  add_executable(demi-water-surface-renderer3d-tests tests/water_surface_renderer3d_tests.cpp)
  target_link_libraries(demi-water-surface-renderer3d-tests PRIVATE demi-render3d-bgfx demi-runtime-lib)
  add_executable(demi-terrain-patch-topology3d-tests
    tests/terrain_patch_topology3d_tests.cpp)
  target_link_libraries(demi-terrain-patch-topology3d-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-terrain-material-array-tests tests/terrain_material_array_tests.cpp)
  target_link_libraries(demi-terrain-material-array-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-terrain-material-residency3d-tests tests/terrain_material_residency3d_tests.cpp)
  target_link_libraries(demi-terrain-material-residency3d-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-terrain-normal-frame-tests tests/terrain_normal_frame_tests.cpp)
  target_compile_features(demi-terrain-normal-frame-tests PRIVATE cxx_std_20)
  target_include_directories(demi-terrain-normal-frame-tests PRIVATE "${CMAKE_SOURCE_DIR}/src")
  add_executable(demi-terrain-gpu-field-data3d-tests
    tests/terrain_gpu_field_data3d_tests.cpp)
  target_link_libraries(demi-terrain-gpu-field-data3d-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-terrain-gpu-field-cache3d-tests
    tests/terrain_gpu_field_cache3d_tests.cpp)
  target_link_libraries(demi-terrain-gpu-field-cache3d-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-terrain-patch-batch3d-tests
    tests/terrain_patch_batch3d_tests.cpp)
  target_link_libraries(demi-terrain-patch-batch3d-tests PRIVATE demi-runtime-lib demi-render3d-bgfx)
  add_executable(demi-shadow-receiver-gradient-tests
    tests/shadow_receiver_gradient_tests.cpp)
  target_compile_features(demi-shadow-receiver-gradient-tests PRIVATE cxx_std_20)
  target_include_directories(demi-shadow-receiver-gradient-tests PRIVATE "${CMAKE_SOURCE_DIR}/src")
  add_executable(demi-shadow-caster-hull-tests tests/shadow_caster_hull_tests.cpp)
  target_link_libraries(demi-shadow-caster-hull-tests PRIVATE demi-render3d-bgfx)
  add_executable(demi-shadow-cascade-layout-tests tests/shadow_cascade_layout_tests.cpp)
  target_link_libraries(demi-shadow-cascade-layout-tests PRIVATE demi-render3d-bgfx demi-runtime-lib)
  target_link_libraries(demi-bgfx-renderer3d-tests PRIVATE demi-render3d-bgfx demi-runtime-lib)
  target_compile_definitions(demi-bgfx-renderer3d-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-bgfx-scene-extraction-tests
    tests/bgfx_scene_extraction_tests.cpp)
  target_link_libraries(demi-bgfx-scene-extraction-tests
    PRIVATE demi-render3d-bgfx)
  add_executable(demi-scene-visibility3d-tests
    tests/scene_visibility3d_tests.cpp)
  target_link_libraries(demi-scene-visibility3d-tests
    PRIVATE demi-render3d-bgfx)
  add_executable(demi-gltf-skinned-model-tests
    tests/gltf_skinned_model_tests.cpp)
  target_link_libraries(demi-gltf-skinned-model-tests PRIVATE demi-core)
  target_compile_definitions(demi-gltf-skinned-model-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-bgfx-2d-app-host-tests
    tests/bgfx_2d_app_host_tests.cpp)
  target_link_libraries(demi-bgfx-2d-app-host-tests PRIVATE demi-runtime-lib)
  add_executable(demi-bgfx-3d-app-host-tests
    tests/bgfx_3d_app_host_tests.cpp)
  target_link_libraries(demi-bgfx-3d-app-host-tests PRIVATE demi-runtime-lib)
  target_compile_definitions(demi-bgfx-3d-app-host-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-iso-canvas-renderer-tests
    tests/iso_canvas_renderer_tests.cpp)
  target_link_libraries(demi-iso-canvas-renderer-tests
    PRIVATE demi-render2d-bgfx)

  add_executable(demi-lua-stub-contract-tests tests/lua_stub_contract_tests.cpp)
  target_link_libraries(demi-lua-stub-contract-tests PRIVATE demi-runtime-lib)
  add_executable(demi-lua-e2e-runner-tests tests/lua_e2e_runner_tests.cpp)
  target_link_libraries(demi-lua-e2e-runner-tests PRIVATE demi-runtime-lib)
  add_executable(demi-lua-http-tests tests/lua_http_tests.cpp)
  target_link_libraries(demi-lua-http-tests PRIVATE demi-runtime-lib sol2::sol2)
  if(UNIX)
    add_executable(demi-http-client-tests tests/http_client_tests.cpp)
    target_link_libraries(demi-http-client-tests PRIVATE demi-runtime-lib mbedtls mbedx509 mbedcrypto Threads::Threads)
    target_compile_definitions(demi-http-client-tests PRIVATE
      DEMI_DTLS_TEST_CERT="${mbedtls_SOURCE_DIR}/framework/data_files/server5.crt"
      DEMI_DTLS_TEST_KEY="${mbedtls_SOURCE_DIR}/framework/data_files/server5.key"
      DEMI_DTLS_TEST_CA="${mbedtls_SOURCE_DIR}/framework/data_files/test-ca2.crt")
  endif()
  add_executable(demi-lua-json-bridge-tests tests/lua_json_bridge_tests.cpp)
  target_link_libraries(demi-lua-json-bridge-tests PRIVATE demi-runtime-lib sol2::sol2)
  target_include_directories(demi-lua-json-bridge-tests BEFORE PRIVATE
    ${CMAKE_SOURCE_DIR}/src/demi/runtime/scripting/lua_compat
    ${lua_SOURCE_DIR})
  foreach(lua_api_test IN ITEMS demi-lua-stub-contract-tests demi-lua-e2e-runner-tests demi-lua-json-bridge-tests)
    if(TARGET lua54)
      target_link_libraries(${lua_api_test} PRIVATE lua54)
    elseif(TARGET demi-server-lua54)
      target_link_libraries(${lua_api_test} PRIVATE demi-server-lua54)
    else()
      target_link_libraries(${lua_api_test} PRIVATE PkgConfig::LUA54)
    endif()
  endforeach()

  add_executable(demi-lua-script-reload-tests tests/lua_script_reload_tests.cpp)
  target_link_libraries(demi-lua-script-reload-tests PRIVATE demi-runtime-lib)
  add_executable(demi-physics2d-hierarchy-joint-tests tests/physics2d_hierarchy_joint_tests.cpp)
  target_link_libraries(demi-physics2d-hierarchy-joint-tests PRIVATE demi-runtime-lib)
  add_executable(demi-lua-scripting-tests tests/lua_scripting_tests.cpp)
  target_link_libraries(demi-lua-scripting-tests PRIVATE demi-runtime-lib)
  add_executable(demi-lua-e2e-tests tests/lua_e2e_tests.cpp)
  target_link_libraries(demi-lua-e2e-tests PRIVATE demi-runtime-lib)
  if(TARGET lua54)
    target_include_directories(demi-lua-e2e-tests PRIVATE ${lua_SOURCE_DIR})
    target_link_libraries(demi-lua-e2e-tests PRIVATE lua54)
  else()
    target_link_libraries(demi-lua-e2e-tests PRIVATE PkgConfig::LUA54)
  endif()
  add_executable(demi-script-property-contract-tests
    tests/script_property_contract_tests.cpp)
  target_link_libraries(demi-script-property-contract-tests
    PRIVATE demi-runtime-lib)

  add_executable(demi-scene-loader-tests tests/scene_loader_tests.cpp)
  target_link_libraries(demi-scene-loader-tests PRIVATE demi-runtime-lib)
  add_executable(demi-prefab-tests tests/prefab_tests.cpp)
  target_link_libraries(demi-prefab-tests PRIVATE demi-core)
  add_executable(demi-ui-tests tests/ui_tests.cpp)
  target_link_libraries(demi-ui-tests PRIVATE demi-core)
  add_executable(demi-ui-step3-tests tests/ui_step3_tests.cpp)
  target_link_libraries(demi-ui-step3-tests PRIVATE demi-core)
  add_executable(demi-text-pipeline-benchmark tests/text_pipeline_benchmark.cpp)
  target_link_libraries(demi-text-pipeline-benchmark PRIVATE demi-graphics-bgfx)
  add_executable(demi-ui-layout-ownership-tests tests/ui_layout_ownership_tests.cpp)
  target_link_libraries(demi-ui-layout-ownership-tests PRIVATE demi-core)
  add_executable(demi-visibility-queries2d-tests tests/visibility_queries2d_tests.cpp)
  target_link_libraries(demi-visibility-queries2d-tests PRIVATE demi-runtime-lib)
  add_executable(demi-fog-of-war2d-tests tests/fog_of_war2d_tests.cpp)
  target_link_libraries(demi-fog-of-war2d-tests PRIVATE demi-core)
  add_executable(demi-regex-matcher-tests tests/regex_matcher_tests.cpp)
  target_link_libraries(demi-regex-matcher-tests PRIVATE demi-runtime-lib)
  add_executable(demi-input-action-tests tests/input_action_tests.cpp)
  target_link_libraries(demi-input-action-tests PRIVATE demi-core)
  add_executable(demi-sprite-animation-tests tests/sprite_animation_tests.cpp)
  target_link_libraries(demi-sprite-animation-tests PRIVATE demi-runtime-lib)
  add_executable(demi-animation-primitives-tests tests/animation_primitives_tests.cpp)
  target_link_libraries(demi-animation-primitives-tests PRIVATE demi-runtime-lib)
  add_executable(demi-animation-phase7-tests tests/animation_phase7_tests.cpp)
  add_executable(demi-visual-animation-budget3d-tests tests/visual_animation_budget3d_tests.cpp)
  target_link_libraries(demi-visual-animation-budget3d-tests PRIVATE demi-runtime-lib)
  target_link_libraries(demi-animation-phase7-tests PRIVATE demi-runtime-lib)
  add_executable(demi-audio-phase7-tests tests/audio_phase7_tests.cpp)
  target_link_libraries(demi-audio-phase7-tests PRIVATE demi-runtime-lib)
  add_executable(demi-asset-pipeline-tests tests/asset_pipeline_tests.cpp)
  target_link_libraries(demi-asset-pipeline-tests PRIVATE demi-core)
  add_executable(demi-terrain-asset-pipeline-tests
    tests/terrain_asset_pipeline_tests.cpp)
  target_link_libraries(demi-terrain-asset-pipeline-tests PRIVATE demi-core)
  add_executable(demi-dependency-graph-tests tests/dependency_graph_tests.cpp)
  target_link_libraries(demi-dependency-graph-tests PRIVATE demi-core)
  add_executable(demi-asset-streaming-tests tests/asset_streaming_tests.cpp)
  target_link_libraries(demi-asset-streaming-tests PRIVATE demi-core)
  target_compile_definitions(demi-asset-streaming-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-lightweight-3d-workflow-tests
    tests/lightweight_3d_workflow_tests.cpp)
  target_link_libraries(demi-lightweight-3d-workflow-tests PRIVATE demi-core)
  add_executable(demi-data-asset-tests tests/data_asset_tests.cpp)
  target_link_libraries(demi-data-asset-tests PRIVATE demi-runtime-lib)
  add_executable(demi-lua-data-bindings-tests
    tests/lua_data_bindings_tests.cpp)
  target_link_libraries(demi-lua-data-bindings-tests PRIVATE demi-runtime-lib)
  add_executable(demi-shader-cooker-tests tests/shader_cooker_tests.cpp)
  target_link_libraries(demi-shader-cooker-tests PRIVATE demi-core)
  target_compile_definitions(demi-shader-cooker-tests PRIVATE
    DEMI_SHADERC_PATH="${DEMI_SHADERC_EXECUTABLE}"
    DEMI_BGFX_SHADER_INCLUDE_DIR="${bgfx_SOURCE_DIR}/bgfx/src")
  if(NOT DEMI_HOST_SHADERC)
    add_dependencies(demi-shader-cooker-tests shaderc)
  endif()
  add_executable(demi-camera2d-tests tests/camera2d_tests.cpp)
  target_link_libraries(demi-camera2d-tests PRIVATE demi-runtime-lib)
  add_executable(demi-tilemap-tests tests/tilemap_tests.cpp)
  target_link_libraries(demi-tilemap-tests PRIVATE demi-runtime-lib)
  add_executable(demi-simulation-tests tests/simulation_tests.cpp)
  target_link_libraries(demi-simulation-tests PRIVATE demi-runtime-lib)
  add_executable(demi-input-replay-tests tests/input_replay_tests.cpp)
  target_link_libraries(demi-input-replay-tests PRIVATE demi-runtime-lib)

  add_executable(demi-network-session-lua-tests tests/network_session_lua_tests.cpp)
  target_link_libraries(demi-network-session-lua-tests PRIVATE demi-runtime-lib)
  add_executable(demi-game-network-session-tests tests/game_network_session_tests.cpp)
  target_link_libraries(demi-game-network-session-tests PRIVATE demi-runtime-lib)
  add_executable(demi-secure-network-session-tests
    tests/secure_network_session_tests.cpp)
  target_link_libraries(demi-secure-network-session-tests PRIVATE demi-runtime-lib)
  add_executable(demi-network-prediction-tests
    tests/network_prediction_tests.cpp)
  target_link_libraries(demi-network-prediction-tests PRIVATE demi-runtime-lib)

  if(DEMI_ENABLE_NETWORK)
    add_executable(demi-network-tests tests/network_tests.cpp)
    target_link_libraries(demi-network-tests PRIVATE demi-runtime-lib)
    target_compile_definitions(demi-network-tests PRIVATE
      DEMI_DTLS_TEST_CERT="${mbedtls_SOURCE_DIR}/framework/data_files/server5.crt"
      DEMI_DTLS_TEST_KEY="${mbedtls_SOURCE_DIR}/framework/data_files/server5.key"
      DEMI_DTLS_TEST_CA="${mbedtls_SOURCE_DIR}/framework/data_files/test-ca2.crt"
    )
    add_executable(demi-network-two-client-tests tests/network_two_client_tests.cpp)
    target_link_libraries(demi-network-two-client-tests PRIVATE demi-runtime-lib)
    add_executable(demi-lua-server-tests tests/lua_server_tests.cpp)
    target_link_libraries(demi-lua-server-tests PRIVATE demi-runtime-lib)
  endif()

  add_executable(demi-game-save-document-tests tests/game_save_document_tests.cpp)
  target_link_libraries(demi-game-save-document-tests PRIVATE demi-runtime-lib)
  add_executable(demi-runtime-profiler-tests tests/runtime_profiler_tests.cpp)
  add_executable(demi-process-resource-sampler-tests tests/process_resource_sampler_tests.cpp)
  target_link_libraries(demi-process-resource-sampler-tests PRIVATE demi-core)
  add_executable(demi-lua-gc-telemetry-tests tests/lua_gc_telemetry_tests.cpp)
  add_executable(demi-lua-worker-tasks-tests tests/lua_worker_tasks_tests.cpp)
  add_executable(demi-terrain-generator-tests tests/terrain_generator_tests.cpp)
  add_executable(demi-terrain-edit-benchmarks tests/terrain_edit_benchmarks.cpp)
  add_executable(demi-terrain-update-tests tests/terrain_update_tests.cpp)
  add_executable(demi-terrain-patch-tests tests/terrain_patch_tests.cpp)
  add_executable(demi-terrain-locality-tests tests/terrain_locality_tests.cpp)
  add_executable(demi-terrain-seed-tests tests/terrain_seed_tests.cpp)
  add_executable(demi-terrain-rule-tests tests/terrain_rule_tests.cpp)
  add_executable(demi-terrain-preset-tests tests/terrain_preset_tests.cpp)
  add_executable(demi-terrain-palette-tests tests/terrain_palette_tests.cpp)
  add_executable(demi-terrain-vegetation-world-tests tests/terrain_vegetation_world_tests.cpp)
  target_link_libraries(demi-terrain-vegetation-world-tests PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-vegetation-residency-tests tests/terrain_vegetation_residency_tests.cpp)
  target_link_libraries(demi-terrain-vegetation-residency-tests PRIVATE demi-core)

  add_executable(demi-terrain-scatter-tests tests/terrain_scatter_tests.cpp)
  add_executable(demi-terrain-region-asset-tests tests/terrain_region_asset_tests.cpp)
  target_link_libraries(demi-terrain-region-asset-tests PRIVATE demi-core)
  target_compile_definitions(demi-terrain-region-asset-tests PRIVATE DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-regional-terrain-morph-tests tests/regional_terrain_morph_tests.cpp)
  target_link_libraries(demi-regional-terrain-morph-tests PRIVATE demi-runtime-lib)
  add_executable(demi-regional-terrain-streaming-tests tests/regional_terrain_streaming_tests.cpp)
  target_link_libraries(demi-regional-terrain-streaming-tests PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-region-tests tests/terrain_region_tests.cpp)
  target_link_libraries(demi-terrain-region-tests PRIVATE demi-core)
  add_executable(demi-terrain-scatter-runtime-tests
    tests/terrain_scatter_runtime_tests.cpp)
  add_executable(demi-terrain-cli-tests
    tests/terrain_cli_tests.cpp
    src/cli/TerrainCompactCommand.cpp
    src/cli/TerrainCommands.cpp)
  target_link_libraries(demi-terrain-patch-tests PRIVATE demi-runtime-lib)
  target_link_libraries(demi-terrain-locality-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-seed-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-rule-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-preset-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-palette-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-scatter-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-scatter-runtime-tests PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-lod-tests tests/terrain_lod_tests.cpp)
  target_link_libraries(demi-terrain-lod-tests PRIVATE demi-core)
  add_executable(demi-terrain-lod-biomes-tests
    tests/terrain_lod_biomes_tests.cpp)
  target_link_libraries(demi-terrain-lod-biomes-tests PRIVATE demi-core)
  add_executable(demi-terrain-lod-residency-tests
    tests/terrain_lod_residency_tests.cpp)
  target_link_libraries(demi-terrain-lod-residency-tests PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-lod-publication-tests
    tests/terrain_lod_publication_tests.cpp)
  target_link_libraries(demi-terrain-lod-publication-tests PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-render-lod-tests tests/terrain_render_lod_tests.cpp)
  target_link_libraries(demi-terrain-render-lod-tests PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-streaming-tests
    tests/terrain_streaming_tests.cpp)
  target_link_libraries(demi-terrain-streaming-tests PRIVATE demi-core)
  add_executable(demi-terrain-drainage-tests tests/terrain_drainage_tests.cpp)
  add_executable(demi-terrain-graph-river-route-tests tests/terrain_graph_river_route_tests.cpp)
  target_link_libraries(demi-terrain-graph-river-route-tests PRIVATE demi-core)
  add_executable(demi-terrain-drainage-route-tests tests/terrain_drainage_route_tests.cpp)
  target_link_libraries(demi-terrain-drainage-route-tests PRIVATE demi-core)
  add_executable(demi-terrain-erosion-tests tests/terrain_erosion_tests.cpp)
  add_executable(demi-terrain-water-tests tests/terrain_water_tests.cpp)
  add_executable(demi-terrain-water-mesh-tests tests/terrain_water_mesh_tests.cpp)
  target_link_libraries(demi-terrain-water-mesh-tests PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-water-world-tests tests/terrain_water_world_tests.cpp)
  target_link_libraries(demi-terrain-water-world-tests PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-water-runtime-tests tests/terrain_water_runtime_tests.cpp)
  target_link_libraries(demi-terrain-water-runtime-tests PRIVATE demi-runtime-lib)
  add_executable(demi-water-gameplay-tests tests/water_gameplay_tests.cpp)
  target_link_libraries(demi-water-gameplay-tests PRIVATE demi-runtime-lib)
  target_compile_definitions(demi-water-gameplay-tests PRIVATE DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-lua-terrain-water-tests tests/lua_terrain_water_tests.cpp)
  target_link_libraries(demi-lua-terrain-water-tests PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-water-queries-tests tests/terrain_water_queries_tests.cpp)
  add_executable(demi-terrain-scatter-constraints-tests
    tests/terrain_scatter_constraints_tests.cpp)
  add_executable(demi-terrain-scatter-layout-tests tests/terrain_scatter_layout_tests.cpp)
  add_executable(demi-terrain-material-layers-tests
    tests/terrain_material_layers_tests.cpp)
  add_executable(demi-terrain-cook-tests tests/terrain_cook_tests.cpp)
  add_executable(demi-terrain-pipeline-tests tests/terrain_pipeline_tests.cpp)
  add_executable(demi-terrain-graph-tests tests/terrain_graph_tests.cpp)
  add_executable(demi-terrain-graph-sediment-masks-tests tests/terrain_graph_sediment_masks_tests.cpp)
  target_link_libraries(demi-terrain-graph-sediment-masks-tests PRIVATE demi-core)
  add_executable(demi-terrain-graph-spatial-masks-tests tests/terrain_graph_spatial_masks_tests.cpp)
  target_link_libraries(demi-terrain-graph-spatial-masks-tests PRIVATE demi-core)
  add_executable(demi-terrain-graph-landform-controls-tests
    tests/terrain_graph_landform_controls_tests.cpp)
  target_link_libraries(demi-terrain-graph-landform-controls-tests PRIVATE demi-core)
  add_executable(demi-terrain-landform-tests tests/terrain_landform_tests.cpp)
  target_link_libraries(demi-terrain-landform-tests PRIVATE demi-core demi-fastnoise)
  add_executable(demi-terrain-cook-node-tests tests/terrain_cook_node_tests.cpp)
  add_executable(demi-material-asset-tests tests/material_asset_tests.cpp)
  add_executable(demi-material-set-tests tests/material_set_tests.cpp)
  target_link_libraries(demi-terrain-drainage-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-erosion-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-water-tests PRIVATE demi-terrain-water)
  target_link_libraries(demi-terrain-water-queries-tests PRIVATE demi-terrain-water)
  target_link_libraries(demi-terrain-scatter-constraints-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-scatter-layout-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-material-layers-tests PRIVATE demi-core)
  add_executable(demi-terrain-asset-validation-tests
    tests/terrain_asset_validation_tests.cpp)
  target_link_libraries(demi-terrain-asset-validation-tests PRIVATE demi-core)
  target_compile_definitions(demi-terrain-asset-validation-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  target_link_libraries(demi-terrain-cook-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-pipeline-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-graph-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-cook-node-tests PRIVATE demi-core)
  target_link_libraries(demi-material-asset-tests PRIVATE demi-core)
  target_link_libraries(demi-material-set-tests PRIVATE demi-core)
  target_compile_definitions(demi-material-asset-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  target_compile_definitions(demi-material-set-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  target_link_libraries(demi-terrain-cli-tests PRIVATE demi-core demi-runtime-lib CLI11::CLI11)
  target_compile_definitions(demi-terrain-palette-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-terrain-layers-tests tests/terrain_layers_tests.cpp)
  add_executable(demi-terrain-world-update-tests tests/terrain_world_update_tests.cpp)
  add_executable(demi-editor-terrain-history-tests tests/editor_terrain_history_tests.cpp)
  add_executable(demi-editor-terrain-graph-document-tests
    tests/editor_terrain_graph_document_tests.cpp)
  target_link_libraries(demi-terrain-update-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-layers-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-world-update-tests PRIVATE demi-runtime-lib)
  target_link_libraries(demi-editor-terrain-history-tests PRIVATE demi-editor-model)
  target_link_libraries(demi-editor-terrain-graph-document-tests PRIVATE demi-editor-model)
  target_link_libraries(demi-terrain-edit-benchmarks PRIVATE demi-runtime-lib)
  add_executable(demi-terrain-cache-tests tests/terrain_cache_tests.cpp)
  target_link_libraries(demi-terrain-cache-tests PRIVATE demi-core Threads::Threads)
  add_executable(demi-terrain-surface-tests tests/terrain_surface_tests.cpp)
  add_executable(demi-terrain-world-tests tests/terrain_world_tests.cpp)
  add_executable(demi-editor-terrain-authoring-tests tests/editor_terrain_authoring_tests.cpp)
  target_link_libraries(demi-editor-terrain-authoring-tests PRIVATE demi-editor-model)
  add_executable(demi-editor-terrain-workspace-tests tests/editor_terrain_workspace_tests.cpp)
  target_link_libraries(demi-editor-terrain-workspace-tests PRIVATE demi-editor-model)
  add_executable(demi-editor-terrain-asset-tests tests/editor_terrain_asset_tests.cpp)
  target_link_libraries(demi-editor-terrain-asset-tests PRIVATE demi-editor-model)
  target_link_libraries(demi-terrain-generator-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-surface-tests PRIVATE demi-core)
  target_link_libraries(demi-terrain-world-tests PRIVATE demi-runtime-lib)
  target_compile_definitions(demi-terrain-world-tests PRIVATE
    DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_executable(demi-lua-worker-context-tests tests/lua_worker_context_tests.cpp)
  add_executable(demi-lua-main-thread-calls-tests tests/lua_main_thread_calls_tests.cpp)
  add_executable(demi-lua-transfer-tests tests/lua_transfer_tests.cpp)
  target_link_libraries(demi-lua-transfer-tests PRIVATE sol2::sol2)
  add_executable(demi-lua-shared-map-tests tests/lua_shared_map_tests.cpp)
  add_executable(demi-lua-task-host-tests tests/lua_task_host_tests.cpp)
  target_link_libraries(demi-lua-task-host-tests PRIVATE demi-runtime-lib)
  add_executable(demi-lua-worker-benchmarks tests/lua_worker_benchmarks.cpp)
  target_link_libraries(demi-lua-worker-benchmarks PRIVATE demi-runtime-lib PkgConfig::LUA54)
  foreach(worker_test IN ITEMS demi-lua-worker-tasks-tests demi-lua-worker-context-tests demi-lua-main-thread-calls-tests demi-lua-transfer-tests demi-lua-shared-map-tests)
    target_link_libraries(${worker_test} PRIVATE demi-runtime-lib PkgConfig::LUA54)
  endforeach()
  add_executable(demi-async-work-queue-tests tests/async_work_queue_tests.cpp)
  add_executable(demi-async-work-strand-tests tests/async_work_strand_tests.cpp)
  target_link_libraries(demi-async-work-strand-tests PRIVATE demi-core Threads::Threads)
  target_link_libraries(demi-async-work-queue-tests PRIVATE demi-core Threads::Threads)
  add_executable(demi-tcp-client-tests tests/tcp_client_tests.cpp)
  target_link_libraries(demi-tcp-client-tests PRIVATE demi-runtime-lib)
  add_executable(demi-database-service-tests tests/database_service_tests.cpp)
  target_link_libraries(demi-database-service-tests PRIVATE demi-runtime-lib)
  add_executable(demi-lua-tcp-tests tests/lua_tcp_tests.cpp)
  target_link_libraries(demi-lua-tcp-tests PRIVATE demi-runtime-lib sol2::sol2)
  add_executable(demi-lua-database-tests tests/lua_database_tests.cpp)
  target_link_libraries(demi-lua-database-tests PRIVATE demi-runtime-lib sol2::sol2)
  foreach(io_test IN ITEMS demi-lua-http-tests demi-lua-tcp-tests demi-lua-database-tests)
    if(TARGET PkgConfig::LUA54)
      target_link_libraries(${io_test} PRIVATE PkgConfig::LUA54)
    else()
      target_link_libraries(${io_test} PRIVATE lua54)
    endif()
  endforeach()
  target_link_libraries(demi-lua-gc-telemetry-tests PRIVATE demi-runtime-lib)
  if(TARGET PkgConfig::LUA54)
    target_link_libraries(demi-lua-gc-telemetry-tests PRIVATE PkgConfig::LUA54)
  else()
    target_link_libraries(demi-lua-gc-telemetry-tests PRIVATE lua54)
  endif()
  add_executable(demi-frame-timing-tests tests/frame_timing_tests.cpp)
  target_link_libraries(demi-frame-timing-tests PRIVATE demi-runtime-lib)
  target_link_libraries(demi-runtime-profiler-tests PRIVATE demi-runtime-lib)
  add_executable(demi-profiler-hud-layout-tests tests/profiler_hud_layout_tests.cpp)
  target_link_libraries(demi-profiler-hud-layout-tests PRIVATE demi-runtime-lib)
  add_executable(demi-isometric-grid-tests tests/isometric_grid_tests.cpp)
  target_link_libraries(demi-isometric-grid-tests PRIVATE demi-core)
  add_executable(demi-navigation2d-tests tests/navigation2d_tests.cpp)
  target_link_libraries(demi-navigation2d-tests PRIVATE demi-core)

  # Assertions are executable checks (and sometimes fixture setup). Never
  # compile them out of tests; production libraries still use Release flags.
  get_property(demi_test_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
  foreach(target IN LISTS demi_test_targets)
    if(target MATCHES "^demi-.*-tests$")
      if(MSVC)
        target_compile_options(${target} PRIVATE /UNDEBUG)
      else()
        target_compile_options(${target} PRIVATE -UNDEBUG)
      endif()
    endif()
  endforeach()

if(UNIX)
  add_executable(demi-desktop-test-commands-tests
    tests/desktop_test_commands_tests.cpp src/cli/TestCommands.cpp)
  target_link_libraries(demi-desktop-test-commands-tests PRIVATE demi-cli-support)
endif()

if(TARGET demi-runtime-lib)
  add_executable(demi-managed-process-tests tests/managed_process_tests.cpp)
  target_link_libraries(demi-managed-process-tests PRIVATE demi-runtime-lib)
endif()

add_executable(demi-gltf-materials-tests tests/gltf_materials_tests.cpp)
target_link_libraries(demi-gltf-materials-tests PRIVATE demi-render3d-bgfx)
target_include_directories(demi-gltf-materials-tests PRIVATE
  "${bgfx_SOURCE_DIR}/bgfx/3rdparty/cgltf")

add_executable(demi-opaque-instance-plan-tests tests/opaque_instance_plan_tests.cpp)
target_link_libraries(demi-opaque-instance-plan-tests PRIVATE demi-render3d-bgfx)

add_executable(demi-model-lod-generation-tests tests/model_lod_generation_tests.cpp)
target_link_libraries(demi-model-lod-generation-tests PRIVATE demi-core)

add_executable(demi-neural-inference-tests tests/neural_inference_tests.cpp)
target_link_libraries(demi-neural-inference-tests PRIVATE demi-runtime-lib)
add_executable(demi-camera-observation2d-tests tests/camera_observation2d_tests.cpp)
target_link_libraries(demi-camera-observation2d-tests PRIVATE demi-runtime-lib)
add_executable(demi-episode-environment-tests tests/episode_environment_tests.cpp)
target_link_libraries(demi-episode-environment-tests PRIVATE demi-learning)
add_executable(demi-lua-camera2d-tests tests/lua_camera2d_tests.cpp)
target_link_libraries(demi-lua-camera2d-tests PRIVATE demi-runtime-lib)

target_compile_definitions(demi-episode-environment-tests PRIVATE DEMI_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_executable(demi-lua-neural-tests tests/lua_neural_tests.cpp)
target_link_libraries(demi-lua-neural-tests PRIVATE demi-runtime-lib)
foreach(neural_target IN ITEMS demi-neural-inference-tests demi-camera-observation2d-tests
    demi-episode-environment-tests demi-lua-camera2d-tests demi-lua-neural-tests)
  if(MSVC)
    target_compile_options(${neural_target} PRIVATE /UNDEBUG)
  else()
    target_compile_options(${neural_target} PRIVATE -UNDEBUG)
  endif()
endforeach()

add_executable(demi-linux-neural-runtime-tests tests/linux_neural_runtime_tests.cpp)
target_link_libraries(demi-linux-neural-runtime-tests PRIVATE demi-cli-support)

add_executable(demi-neural-asset-tests tests/neural_asset_tests.cpp)
target_link_libraries(demi-neural-asset-tests PRIVATE demi-core)

# Manual hardware benchmark: deliberately excluded from deterministic CTest gates.
add_executable(demi-neural-scaling-benchmark tests/neural_scaling_benchmark.cpp)
target_link_libraries(demi-neural-scaling-benchmark PRIVATE demi-runtime-lib)
