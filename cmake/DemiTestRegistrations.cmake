# Unit, subsystem, CLI, and networking test registration.
add_test(NAME demi-component-storage-tests COMMAND demi-component-storage-tests)
add_test(NAME demi-entity-collection-tests COMMAND demi-entity-collection-tests)
add_test(NAME demi-prefab-origin-index-tests COMMAND demi-prefab-origin-index-tests)
add_test(NAME demi-editor-game-authoring-tests COMMAND demi-editor-game-authoring-tests $<TARGET_FILE:demi-runtime>)
set_tests_properties(demi-editor-game-authoring-tests PROPERTIES ENVIRONMENT "DEMI_HEADLESS=1" TIMEOUT 60)
add_test(NAME demi-editor-hierarchy-reveal-tests COMMAND demi-editor-hierarchy-reveal-tests)
add_test(NAME demi-editor-hud-flow-placement-tests COMMAND demi-editor-hud-flow-placement-tests)
add_test(NAME demi-editor-camera-alignment-tests COMMAND demi-editor-camera-alignment-tests)
add_test(NAME demi-editor-prefab-conversion-tests COMMAND demi-editor-prefab-conversion-tests)
add_test(NAME demi-editor-prefab-authoring-tests COMMAND demi-editor-prefab-authoring-tests)
add_test(NAME demi-editor-prefab-components-tests COMMAND demi-editor-prefab-components-tests)
add_test(NAME demi-editor-structured-value-tests COMMAND demi-editor-structured-value-tests)
add_test(NAME demi-editor-reference-control-tests COMMAND demi-editor-reference-control-tests)
add_test(NAME demi-editor-drag-authoring-tests COMMAND demi-editor-drag-authoring-tests)
add_test(NAME demi-editor-terrain-graph-ui-tests COMMAND demi-editor-terrain-graph-ui-tests)
add_test(NAME demi-editor-data-asset-creation-tests COMMAND demi-editor-data-asset-creation-tests)
add_test(NAME demi-editor-data-asset-controls-tests COMMAND demi-editor-data-asset-controls-tests)
add_test(NAME demi-editor-value-history-tests COMMAND demi-editor-value-history-tests)
add_test(NAME demi-editor-color-control-tests COMMAND demi-editor-color-control-tests)
add_test(NAME demi-editor-palette-card-tests COMMAND demi-editor-palette-card-tests)
add_test(NAME demi-editor-terrain-graph-settings-tests COMMAND demi-editor-terrain-graph-settings-tests)
add_test(NAME demi-editor-render-view-tests COMMAND demi-editor-render-view-tests)
add_test(NAME demi-editor-document-sessions-tests COMMAND demi-editor-document-sessions-tests)
add_test(NAME demi-editor-docking-ui-tests COMMAND demi-editor-docking-ui-tests)
add_test(NAME demi-editor-console-docking-tests COMMAND demi-editor-console-docking-tests)
add_test(NAME demi-editor-shell-docking-tests COMMAND demi-editor-shell-docking-tests)
add_test(NAME demi-editor-authoring-clipboard-tests COMMAND demi-editor-authoring-clipboard-tests)
add_test(NAME demi-editor-terrain-asset-tests COMMAND demi-editor-terrain-asset-tests)
add_test(NAME demi-editor-entity-bounds3d-tests COMMAND demi-editor-entity-bounds3d-tests)
add_test(NAME demi-editor-dialog-layout-tests COMMAND demi-editor-dialog-layout-tests)
add_test(NAME demi-editor-settings-layout-tests COMMAND demi-editor-settings-layout-tests)
add_test(NAME demi-project-discovery-tests COMMAND demi-project-discovery-tests)
add_test(NAME demi-prefab-template-cache-tests COMMAND demi-prefab-template-cache-tests)
add_test(NAME demi-variable-font-tests COMMAND demi-variable-font-tests)
add_test(NAME demi-cosmetic-debris3d-tests COMMAND demi-cosmetic-debris3d-tests)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME demi-profile-foliage-orbit-tests
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/profile_foliage_orbit_tests.py")
add_test(NAME demi-cli-arguments-tests
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/cli_arguments_tests.py"
    $<TARGET_FILE:demi> $<TARGET_FILE:demi-runtime> $<TARGET_FILE:demi-editor>)

add_test(NAME demi-bgfx-vk-pipeline-ownership-tests
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/bgfx_vk_pipeline_ownership_tests.py"
    "${bgfx_SOURCE_DIR}/bgfx/src/renderer_vk.cpp" "${CMAKE_CXX_COMPILER}")
add_test(NAME demi-bgfx-vk-program-bindings-tests
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/bgfx_vk_program_bindings_tests.py"
    "${bgfx_SOURCE_DIR}/bgfx/src/renderer_vk.cpp" "${CMAKE_CXX_COMPILER}")
add_test(NAME demi-bgfx-vk-swapchain-allocation-tests
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/bgfx_vk_swapchain_allocation_tests.py"
    "${bgfx_SOURCE_DIR}/bgfx/src/renderer_vk.cpp" "${CMAKE_CXX_COMPILER}")

add_test(NAME demi-headless-e2e-tests
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/headless_e2e_tests.py" $<TARGET_FILE:demi>)
set_tests_properties(demi-headless-e2e-tests PROPERTIES TIMEOUT 60)

add_test(NAME demi-doc-prefab-examples
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/docs_prefab_examples_tests.py"
    --binary $<TARGET_FILE:demi>)
set_tests_properties(demi-doc-prefab-examples PROPERTIES TIMEOUT 60)
add_test(NAME demi-doc-lua-service-names
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/docs_lua_service_names_tests.py")
add_test(NAME demi-android-crowd-benchmark-tests
  COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/android_crowd_benchmark_tests.py")
add_test(NAME demi-bgfx-android-suboptimal-patch-tests
  COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/bgfx_android_suboptimal_patch_tests.py")
add_test(NAME demi-android-device-tool-tests
  COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/android_device_tool_tests.py")
add_test(NAME demi-smoke-tests COMMAND demi-smoke-tests ${CMAKE_SOURCE_DIR})
add_test(NAME demi-project-build-settings-tests
  COMMAND demi-project-build-settings-tests)
add_test(NAME demi-application-permissions-tests
  COMMAND demi-application-permissions-tests)
add_test(NAME demi-project-templates-tests COMMAND demi-project-templates-tests)
add_test(NAME demi-build-service-tests COMMAND demi-build-service-tests)
add_test(NAME demi-editor-workspace-tests COMMAND demi-editor-workspace-tests)
add_test(NAME demi-editor-source-workflow-tests COMMAND demi-editor-source-workflow-tests)
add_test(NAME demi-editor-project-document-tests
  COMMAND demi-editor-project-document-tests)
add_test(NAME demi-editor-asset-workflow-tests
  COMMAND demi-editor-asset-workflow-tests)
add_test(NAME demi-editor-folder-dialog-tests COMMAND demi-editor-folder-dialog-tests)
add_test(NAME demi-editor-asset-drop-tests
  COMMAND demi-editor-asset-drop-tests)
add_test(NAME demi-editor-specialized-document-tests
  COMMAND demi-editor-specialized-document-tests)
add_test(NAME demi-editor-asset-group-document-tests
  COMMAND demi-editor-asset-group-document-tests)
add_test(NAME demi-editor-scene-view-state-tests
  COMMAND demi-editor-scene-view-state-tests)
add_test(NAME demi-editor-2d-scene-view-tests
  COMMAND demi-editor-2d-scene-view-tests)
add_test(NAME demi-editor-viewport-tool-tests
  COMMAND demi-editor-viewport-tool-tests)
add_test(NAME demi-editor-scene-document-tests
  COMMAND demi-editor-scene-document-tests)
add_test(NAME demi-editor-scene-commands-tests
  COMMAND demi-editor-scene-commands-tests)
add_test(NAME demi-editor-authoring-workflow-tests
  COMMAND demi-editor-authoring-workflow-tests)
add_test(NAME demi-editor-inspector-model-tests
  COMMAND demi-editor-inspector-model-tests)
add_test(NAME demi-editor-entity-hierarchy-tests
  COMMAND demi-editor-entity-hierarchy-tests)
add_test(NAME demi-editor-hud-hierarchy-tests
  COMMAND demi-editor-hud-hierarchy-tests)
add_test(NAME demi-editor-hud-document-tests
  COMMAND demi-editor-hud-document-tests)
add_test(NAME demi-editor-imgui-input-tests
  COMMAND demi-editor-imgui-input-tests)
add_test(NAME demi-editor-diagnostics-profiler-tests
  COMMAND demi-editor-diagnostics-profiler-tests)
add_test(NAME demi-editor-profiler-overview-tests COMMAND demi-editor-profiler-overview-tests)
add_test(NAME demi-editor-recovery-preferences-tests
  COMMAND demi-editor-recovery-preferences-tests)
add_test(NAME demi-editor-workspace-layout-tests
  COMMAND demi-editor-workspace-layout-tests)
add_test(NAME demi-editor-docking-state-tests
  COMMAND demi-editor-docking-state-tests)
add_test(NAME demi-editor-docking-workspace-tests
  COMMAND demi-editor-docking-workspace-tests)
add_test(NAME demi-editor-lua-component-metadata-tests
  COMMAND demi-editor-lua-component-metadata-tests)
add_test(NAME demi-authored-json-patch-tests
  COMMAND demi-authored-json-patch-tests)
add_test(NAME demi-editor-release-workflow-tests
  COMMAND demi-editor-release-workflow-tests)
add_test(NAME demi-editor-android-packaging-tests
  COMMAND demi-editor-android-packaging-tests)
set_tests_properties(demi-editor-android-packaging-tests PROPERTIES
  RUN_SERIAL TRUE
  LABELS "editor;packaging;android;capability-gate")
find_program(DEMI_AAPT_EXECUTABLE NAMES aapt)
if(DEMI_AAPT_EXECUTABLE)
  set(DEMI_EDITOR_ANDROID_APK
    "${CMAKE_SOURCE_DIR}/examples/minimal_2d_android/build/android/minimal_2d_android-debug.apk")
  add_test(NAME demi-editor-android-package-identity
    COMMAND "${DEMI_AAPT_EXECUTABLE}" dump badging "${DEMI_EDITOR_ANDROID_APK}")
  set_tests_properties(demi-editor-android-package-identity PROPERTIES
    DEPENDS demi-editor-android-packaging-tests
    PASS_REGULAR_EXPRESSION
      "package: name='dev.jeapi.demi.minimal_2d_android' versionCode='1' versionName='1.0.0'")
  add_test(NAME demi-editor-android-package-sdk
    COMMAND "${DEMI_AAPT_EXECUTABLE}" dump badging "${DEMI_EDITOR_ANDROID_APK}")
  set_tests_properties(demi-editor-android-package-sdk PROPERTIES
    DEPENDS demi-editor-android-packaging-tests
    PASS_REGULAR_EXPRESSION "sdkVersion:'26'")
  add_test(NAME demi-editor-android-package-label
    COMMAND "${DEMI_AAPT_EXECUTABLE}" dump badging "${DEMI_EDITOR_ANDROID_APK}")
  set_tests_properties(demi-editor-android-package-label PROPERTIES
    DEPENDS demi-editor-android-packaging-tests
    PASS_REGULAR_EXPRESSION "application-label:'Minimal 2D Android'")
  add_test(NAME demi-editor-android-package-abi
    COMMAND "${DEMI_AAPT_EXECUTABLE}" dump badging "${DEMI_EDITOR_ANDROID_APK}")
  set_tests_properties(demi-editor-android-package-abi PROPERTIES
    DEPENDS demi-editor-android-packaging-tests
    PASS_REGULAR_EXPRESSION "native-code: 'arm64-v8a'")
  add_test(NAME demi-editor-android-package-permission
    COMMAND "${DEMI_AAPT_EXECUTABLE}" dump permissions "${DEMI_EDITOR_ANDROID_APK}")
  set_tests_properties(demi-editor-android-package-permission PROPERTIES
    DEPENDS demi-editor-android-packaging-tests
    PASS_REGULAR_EXPRESSION "uses-permission: name='android.permission.INTERNET'")
  add_test(NAME demi-editor-android-package-branding
    COMMAND "${DEMI_AAPT_EXECUTABLE}" list "${DEMI_EDITOR_ANDROID_APK}")
  set_tests_properties(demi-editor-android-package-branding PROPERTIES
    DEPENDS demi-editor-android-packaging-tests
    PASS_REGULAR_EXPRESSION "res/drawable-nodpi-v4/demi_splash.png")
  add_test(NAME demi-editor-android-package-icon
    COMMAND "${DEMI_AAPT_EXECUTABLE}" list "${DEMI_EDITOR_ANDROID_APK}")
  set_tests_properties(demi-editor-android-package-icon PROPERTIES
    DEPENDS demi-editor-android-packaging-tests
    PASS_REGULAR_EXPRESSION "res/drawable-nodpi-v4/demi_app_icon.png")
endif()
add_test(NAME demi-editor-play-session-tests
  COMMAND demi-editor-play-session-tests)
add_test(NAME demi-editor-help COMMAND demi-editor --help)
add_test(NAME demi-doctor-service-tests COMMAND demi-doctor-service-tests)
add_test(NAME demi-package-manager-tests COMMAND demi-package-manager-tests)
add_test(NAME demi-package-cli-defaults
  COMMAND ${CMAKE_COMMAND} -DDEMI=$<TARGET_FILE:demi>
    -P ${CMAKE_SOURCE_DIR}/tests/package_cli_defaults.cmake)
foreach(package_name IN ITEMS
    events controllers health projectiles interactions checkpoints camera inventory encounters third_person destruction)
  add_test(NAME demi-gameplay-package-${package_name}
    COMMAND demi package test
      ${CMAKE_SOURCE_DIR}/packages/sources/demi.gameplay.${package_name})
  set_tests_properties(demi-gameplay-package-${package_name}
    PROPERTIES LABELS "packages;gameplay")
endforeach()
add_test(NAME demi-network-lobby-package
  COMMAND demi package test
    ${CMAKE_SOURCE_DIR}/packages/sources/demi.network.lobby)
set_tests_properties(demi-network-lobby-package
  PROPERTIES LABELS "packages;network")
add_test(NAME demi-ui-localization-package
  COMMAND demi package test
    ${CMAKE_SOURCE_DIR}/packages/sources/demi.ui.localization)
set_tests_properties(demi-ui-localization-package
  PROPERTIES LABELS "packages;ui;localization")
add_test(NAME demi-ui-orbit-package
  COMMAND demi package test
    ${CMAKE_SOURCE_DIR}/packages/sources/demi.ui.orbit)
set_tests_properties(demi-ui-orbit-package PROPERTIES LABELS "packages;ui")
add_test(NAME demi-project-watch-reload-tests
  COMMAND demi-project-watch-reload-tests)
add_test(NAME demi-capability-manifest-tests
  COMMAND demi-capability-manifest-tests ${CMAKE_SOURCE_DIR})
add_test(NAME demi-runtime-object-model-tests
  COMMAND demi-runtime-object-model-tests)
add_test(NAME demi-component-schema-tests COMMAND demi-component-schema-tests)
add_test(NAME demi-atomic-text-file-tests COMMAND demi-atomic-text-file-tests)
add_test(NAME demi-voxel-mesh-builder-tests COMMAND demi-voxel-mesh-builder-tests)
add_test(NAME demi-entity-lookup-tests COMMAND demi-entity-lookup-tests)
add_test(NAME demi-prefab-preparation-tests COMMAND demi-prefab-preparation-tests)
add_test(NAME demi-runtime-scene-prefab-tests
  COMMAND demi-runtime-scene-prefab-tests)
add_test(NAME demi-runtime-lifetime-failure-tests
  COMMAND demi-runtime-lifetime-failure-tests)
add_test(NAME demi-runtime-asset-service-tests
  COMMAND demi-runtime-asset-service-tests)
set_tests_properties(demi-runtime-lifetime-failure-tests
  PROPERTIES LABELS "lifetime")
add_test(NAME demi-capabilities-export
  COMMAND demi capabilities export
    --output ${CMAKE_BINARY_DIR}/generated/capabilities.json)
add_test(NAME demi-capabilities-check
  COMMAND demi capabilities check)
add_test(NAME demi-capabilities-reference-gates
  COMMAND demi capabilities verify-gates)
add_test(NAME demi-physics2d-tests COMMAND demi-physics2d-tests)
add_test(NAME demi-blast-family3d-tests COMMAND demi-blast-family3d-tests)
add_test(NAME demi-fracture-asset-tests COMMAND demi-fracture-asset-tests)
add_test(NAME demi-fracture-prefab-tests COMMAND demi-fracture-prefab-tests)
add_test(NAME demi-destruction-world3d-tests COMMAND demi-destruction-world3d-tests)
add_test(NAME demi-jolt-body-batch3d-tests COMMAND demi-jolt-body-batch3d-tests)
add_test(NAME demi-physics3d-tests COMMAND demi-physics3d-tests)
add_test(NAME demi-collider-shape-asset-tests COMMAND demi-collider-shape-asset-tests)
add_test(NAME demi-compound-collider-asset-tests COMMAND demi-compound-collider-asset-tests)
add_test(NAME demi-physics-contact-phases3d-tests COMMAND demi-physics-contact-phases3d-tests)
add_test(NAME demi-transform3d-hierarchy-tests
  COMMAND demi-transform3d-hierarchy-tests)
add_test(NAME demi-validation-3d-tests COMMAND demi-validation-3d-tests)
add_test(NAME demi-render-phase6-tests COMMAND demi-render-phase6-tests)
add_test(NAME demi-job-system-tests COMMAND demi-job-system-tests)
add_test(NAME demi-bgfx-graphics-device-tests
  COMMAND demi-bgfx-graphics-device-tests)
add_test(NAME demi-platform-input-tests COMMAND demi-platform-input-tests)
add_test(NAME demi-sdl-platform-host-tests COMMAND demi-sdl-platform-host-tests)
add_test(NAME demi-resource-handle-tests COMMAND demi-resource-handle-tests)
add_test(NAME demi-material-shader-link-tests COMMAND demi-material-shader-link-tests)
add_test(NAME demi-bgfx-gpu-resources-tests COMMAND demi-bgfx-gpu-resources-tests)
add_test(NAME demi-quad-batch-tests COMMAND demi-quad-batch-tests)
add_test(NAME demi-render-commands-tests COMMAND demi-render-commands-tests)
add_test(NAME demi-canvas2d-tests COMMAND demi-canvas2d-tests)
add_test(NAME demi-font-atlas2d-tests COMMAND demi-font-atlas2d-tests)
add_test(NAME demi-image-decoder2d-tests COMMAND demi-image-decoder2d-tests)
add_test(NAME demi-ui-canvas-renderer-tests
  COMMAND demi-ui-canvas-renderer-tests)
add_test(NAME demi-color-packing2d-tests COMMAND demi-color-packing2d-tests)
add_test(NAME demi-collider-canvas-renderer-tests
  COMMAND demi-collider-canvas-renderer-tests)
add_test(NAME demi-texture-library2d-tests
  COMMAND demi-texture-library2d-tests)
add_test(NAME demi-sprite-canvas-renderer-tests
  COMMAND demi-sprite-canvas-renderer-tests)
add_test(NAME demi-tilemap-canvas-renderer-tests
  COMMAND demi-tilemap-canvas-renderer-tests)
add_test(NAME demi-bgfx2d-effect-renderers-tests
  COMMAND demi-bgfx2d-effect-renderers-tests)
add_test(NAME demi-debug-label-layout-tests
  COMMAND demi-debug-label-layout-tests)
add_test(NAME demi-bgfx-renderer2d-tests COMMAND demi-bgfx-renderer2d-tests)
add_test(NAME demi-material-library-tests COMMAND demi-material-library-tests)
add_test(NAME demi-primitive-canvas3d-tests COMMAND demi-primitive-canvas3d-tests)
add_test(NAME demi-debug-geometry3d-tests COMMAND demi-debug-geometry3d-tests)
add_test(NAME demi-gpu-mesh3d-tests COMMAND demi-gpu-mesh3d-tests)
add_test(NAME demi-gpu-skinning3d-tests COMMAND demi-gpu-skinning3d-tests)
add_test(NAME demi-bgfx-profile-callback-tests COMMAND demi-bgfx-profile-callback-tests)
set_tests_properties(demi-gpu-skinning3d-tests PROPERTIES ENVIRONMENT "DEMI_GPU_SKINNING=1")
add_test(NAME demi-mesh-deformation3d-tests COMMAND demi-mesh-deformation3d-tests)
add_test(NAME demi-mesh-geometry3d-tests COMMAND demi-mesh-geometry3d-tests)
add_test(NAME demi-bgfx-renderer3d-tests COMMAND demi-bgfx-renderer3d-tests)
add_test(NAME demi-bgfx-static-model-batching-tests
  COMMAND demi-bgfx-renderer3d-tests --static-model-batching)
add_test(NAME demi-gpu-instance-compaction-tests COMMAND demi-gpu-instance-compaction-tests)
set_tests_properties(demi-gpu-instance-compaction-tests PROPERTIES TIMEOUT 120 ENVIRONMENT "DEMI_GPU_INSTANCE_CULL=1")
add_test(NAME demi-foliage-voxel-gpu3d-tests COMMAND demi-foliage-voxel-gpu3d-tests)
set_tests_properties(demi-foliage-voxel-gpu3d-tests PROPERTIES TIMEOUT 60)
add_test(NAME demi-gpu-compute-gpu3d-tests COMMAND demi-gpu-compute-gpu3d-tests)
set_tests_properties(demi-gpu-compute-gpu3d-tests PROPERTIES TIMEOUT 60)
add_test(NAME demi-foliage-voxel3d-tests COMMAND demi-foliage-voxel3d-tests)
set_tests_properties(demi-foliage-voxel3d-tests PROPERTIES TIMEOUT 60)
add_test(NAME demi-post-process3d-tests COMMAND demi-post-process3d-tests)
set_tests_properties(demi-post-process3d-tests PROPERTIES TIMEOUT 60)
add_test(NAME demi-underwater-camera3d-tests COMMAND demi-underwater-camera3d-tests)
add_test(NAME demi-opaque-scene-capture3d-tests COMMAND demi-opaque-scene-capture3d-tests)
add_test(NAME demi-water-surface-renderer3d-tests COMMAND demi-water-surface-renderer3d-tests)
add_test(NAME demi-shadow-receiver-gradient-tests
  COMMAND demi-shadow-receiver-gradient-tests)
add_test(NAME demi-shadow-cascade-layout-tests COMMAND demi-shadow-cascade-layout-tests)
add_test(NAME demi-shadow-caster-hull-tests COMMAND demi-shadow-caster-hull-tests)
add_test(NAME demi-bgfx-scene-extraction-tests
  COMMAND demi-bgfx-scene-extraction-tests)
add_test(NAME demi-scene-visibility3d-tests
  COMMAND demi-scene-visibility3d-tests)
add_test(NAME demi-gltf-skinned-model-tests COMMAND demi-gltf-skinned-model-tests)
add_test(NAME demi-bgfx-2d-app-host-tests
  COMMAND demi-bgfx-2d-app-host-tests)
add_test(NAME demi-bgfx-3d-app-host-tests
  COMMAND demi-bgfx-3d-app-host-tests)
add_test(NAME demi-iso-canvas-renderer-tests
  COMMAND demi-iso-canvas-renderer-tests)
add_test(NAME demi-lua-stub-contract-tests COMMAND demi-lua-stub-contract-tests ${CMAKE_SOURCE_DIR})
add_test(NAME demi-lua-scripting-tests COMMAND demi-lua-scripting-tests)
add_test(NAME demi-lua-e2e-tests COMMAND demi-lua-e2e-tests)
add_test(NAME demi-lua-e2e-runner-tests COMMAND demi-lua-e2e-runner-tests)
add_test(NAME demi-lua-http-tests COMMAND demi-lua-http-tests)
set_tests_properties(demi-lua-http-tests PROPERTIES LABELS "network;http" TIMEOUT 30)
if(TARGET demi-http-client-tests)
  add_test(NAME demi-http-client-tests COMMAND demi-http-client-tests)
  set_tests_properties(demi-http-client-tests PROPERTIES LABELS "network;http" TIMEOUT 60)
endif()
add_test(NAME demi-lua-json-bridge-tests COMMAND demi-lua-json-bridge-tests)
add_test(NAME demi-script-property-contract-tests
  COMMAND demi-script-property-contract-tests)
add_test(NAME demi-scene-loader-tests COMMAND demi-scene-loader-tests ${CMAKE_SOURCE_DIR})
add_test(NAME demi-prefab-tests COMMAND demi-prefab-tests)
add_test(NAME demi-ui-tests COMMAND demi-ui-tests)
add_test(NAME demi-ui-step3-tests COMMAND demi-ui-step3-tests)
add_test(NAME demi-regex-matcher-tests COMMAND demi-regex-matcher-tests)
add_test(NAME demi-input-action-tests COMMAND demi-input-action-tests)
add_test(NAME demi-sprite-animation-tests COMMAND demi-sprite-animation-tests)
add_test(NAME demi-animation-primitives-tests COMMAND demi-animation-primitives-tests)
add_test(NAME demi-animation-phase7-tests COMMAND demi-animation-phase7-tests)
add_test(NAME demi-visual-animation-budget3d-tests COMMAND demi-visual-animation-budget3d-tests)
add_test(NAME demi-audio-phase7-tests COMMAND demi-audio-phase7-tests)
add_test(NAME demi-asset-pipeline-tests COMMAND demi-asset-pipeline-tests)
add_test(NAME demi-terrain-asset-pipeline-tests COMMAND demi-terrain-asset-pipeline-tests)
add_test(NAME demi-asset-streaming-tests COMMAND demi-asset-streaming-tests)
add_test(NAME demi-dependency-graph-tests COMMAND demi-dependency-graph-tests)
add_test(NAME demi-prototype-texture-package-tests
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/test_prototype_texture_package.py"
          --demi "$<TARGET_FILE:demi>")
set_tests_properties(demi-prototype-texture-package-tests PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
add_test(NAME demi-lightweight-3d-workflow-tests
  COMMAND demi-lightweight-3d-workflow-tests)
add_test(NAME demi-data-asset-tests COMMAND demi-data-asset-tests)
add_test(NAME demi-lua-data-bindings-tests COMMAND demi-lua-data-bindings-tests)
add_test(NAME demi-shader-cooker-tests COMMAND demi-shader-cooker-tests)
add_test(NAME demi-camera2d-tests COMMAND demi-camera2d-tests)
add_test(NAME demi-tilemap-tests COMMAND demi-tilemap-tests)
add_test(NAME demi-simulation-tests COMMAND demi-simulation-tests)
  add_test(NAME demi-input-replay-tests COMMAND demi-input-replay-tests)

  add_test(NAME demi-game-save-document-tests COMMAND demi-game-save-document-tests)
  add_test(NAME demi-runtime-profiler-tests COMMAND demi-runtime-profiler-tests)
  add_test(NAME demi-process-resource-sampler-tests COMMAND demi-process-resource-sampler-tests)
  add_test(NAME demi-lua-gc-telemetry-tests COMMAND demi-lua-gc-telemetry-tests)
  add_test(NAME demi-terrain-water-mesh-tests COMMAND demi-terrain-water-mesh-tests)
  add_test(NAME demi-terrain-water-world-tests COMMAND demi-terrain-water-world-tests)
  add_test(NAME demi-terrain-water-runtime-tests COMMAND demi-terrain-water-runtime-tests)
  add_test(NAME demi-water-gameplay-tests COMMAND demi-water-gameplay-tests)
  set_tests_properties(demi-water-gameplay-tests PROPERTIES TIMEOUT 30)
  add_test(NAME demi-lua-terrain-water-tests COMMAND demi-lua-terrain-water-tests)
  set_tests_properties(demi-terrain-water-mesh-tests demi-terrain-water-world-tests
    demi-terrain-water-runtime-tests demi-lua-terrain-water-tests
    PROPERTIES TIMEOUT 30)
  foreach(async_test IN ITEMS terrain-vegetation-world terrain-vegetation-residency terrain-patch terrain-locality terrain-seed terrain-rule terrain-preset terrain-palette terrain-scatter terrain-scatter-runtime terrain-lod terrain-lod-biomes terrain-streaming terrain-scatter-constraints terrain-material-layers terrain-scatter-layout terrain-drainage terrain-erosion terrain-water terrain-water-queries terrain-cook terrain-cook-node terrain-pipeline terrain-graph material-asset material-set terrain-asset-validation terrain-cli terrain-update terrain-layers terrain-world-update editor-terrain-history editor-terrain-graph-document editor-terrain-workspace editor-terrain-authoring terrain-cache terrain-generator terrain-surface terrain-world lua-worker-tasks lua-worker-context lua-main-thread-calls lua-transfer lua-shared-map lua-task-host async-work-queue async-work-strand tcp-client database-service lua-tcp lua-database)
    add_test(NAME demi-${async_test}-tests COMMAND demi-${async_test}-tests)
    set_tests_properties(demi-${async_test}-tests PROPERTIES TIMEOUT 30)
  endforeach()
  add_test(NAME demi-frame-timing-tests COMMAND demi-frame-timing-tests)
  add_test(NAME demi-terrain-lod-residency-tests
    COMMAND demi-terrain-lod-residency-tests)
  set_tests_properties(demi-terrain-lod-residency-tests PROPERTIES TIMEOUT 30)
  add_test(NAME demi-terrain-lod-publication-tests
    COMMAND demi-terrain-lod-publication-tests)
  set_tests_properties(demi-terrain-lod-publication-tests PROPERTIES TIMEOUT 30)
  add_test(NAME demi-terrain-render-lod-tests COMMAND demi-terrain-render-lod-tests)
  add_test(NAME demi-terrain-graph-river-route-tests COMMAND demi-terrain-graph-river-route-tests)
  set_tests_properties(demi-terrain-graph-river-route-tests PROPERTIES TIMEOUT 30)
  add_test(NAME demi-terrain-drainage-route-tests COMMAND demi-terrain-drainage-route-tests)
  set_tests_properties(demi-terrain-drainage-route-tests PROPERTIES TIMEOUT 30)
  add_test(NAME demi-terrain-graph-sediment-masks-tests COMMAND demi-terrain-graph-sediment-masks-tests)
  set_tests_properties(demi-terrain-graph-sediment-masks-tests PROPERTIES TIMEOUT 30)
  add_test(NAME demi-terrain-graph-spatial-masks-tests COMMAND demi-terrain-graph-spatial-masks-tests)
  set_tests_properties(demi-terrain-graph-spatial-masks-tests PROPERTIES TIMEOUT 30)
  add_test(NAME demi-terrain-graph-landform-controls-tests
    COMMAND demi-terrain-graph-landform-controls-tests)
  set_tests_properties(demi-terrain-graph-landform-controls-tests PROPERTIES TIMEOUT 30)
  add_test(NAME demi-terrain-landform-tests COMMAND demi-terrain-landform-tests)
  set_tests_properties(demi-terrain-landform-tests PROPERTIES TIMEOUT 30)
  add_test(NAME demi-terrain-patch-topology3d-tests COMMAND demi-terrain-patch-topology3d-tests)
  add_test(NAME demi-terrain-material-array-tests COMMAND demi-terrain-material-array-tests)
  add_test(NAME demi-terrain-material-residency3d-tests COMMAND demi-terrain-material-residency3d-tests)
  set_tests_properties(demi-terrain-material-array-tests demi-terrain-material-residency3d-tests PROPERTIES TIMEOUT 60)
  add_test(NAME demi-terrain-normal-frame-tests COMMAND demi-terrain-normal-frame-tests)
  add_test(NAME demi-terrain-gpu-field-data3d-tests COMMAND demi-terrain-gpu-field-data3d-tests)
  add_test(NAME demi-terrain-gpu-field-cache3d-tests COMMAND demi-terrain-gpu-field-cache3d-tests)
  add_test(NAME demi-terrain-patch-batch3d-tests COMMAND demi-terrain-patch-batch3d-tests)
  set_tests_properties(demi-terrain-gpu-field-cache3d-tests demi-terrain-patch-batch3d-tests
    PROPERTIES TIMEOUT 30)
  set_tests_properties(demi-terrain-patch-topology3d-tests demi-terrain-gpu-field-data3d-tests
    PROPERTIES TIMEOUT 30)
  set_tests_properties(demi-terrain-render-lod-tests PROPERTIES TIMEOUT 30)
  add_test(NAME demi-visible-timing-summary-tests
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/visible_timing_summary_tests.py")
  add_test(NAME demi-profiler-hud-layout-tests COMMAND demi-profiler-hud-layout-tests)
  add_test(NAME demi-isometric-grid-tests COMMAND demi-isometric-grid-tests)
  add_test(NAME demi-navigation2d-tests COMMAND demi-navigation2d-tests)
add_test(NAME demi-prefab-inspect-cli
  COMMAND demi prefab inspect ${CMAKE_SOURCE_DIR}/examples/minimal_3d/prefabs/player.prefab.json)
add_test(NAME demi-scene-expand-cli
  COMMAND demi scene expand ${CMAKE_SOURCE_DIR}/examples/minimal_3d/scenes/main.scene.json)
add_test(NAME demi-scene-diff-cli
  COMMAND demi scene diff ${CMAKE_SOURCE_DIR}/examples/minimal_3d/scenes/main.scene.json ${CMAKE_SOURCE_DIR}/examples/minimal_3d/scenes/main.scene.json)
add_test(NAME demi-network-session-lua-tests COMMAND demi-network-session-lua-tests)
add_test(NAME demi-game-network-session-tests COMMAND demi-game-network-session-tests)
add_test(NAME demi-secure-network-session-tests COMMAND demi-secure-network-session-tests)
add_test(NAME demi-network-prediction-tests COMMAND demi-network-prediction-tests)
if(DEMI_ENABLE_NETWORK)
  add_test(NAME demi-server-headless-ffa-smoke
    COMMAND demi-server run --project
      ${CMAKE_SOURCE_DIR}/examples/multiplayer_ffa_shooter/demi.project.json
      --max-frames 3)
  add_test(NAME demi-network-tests COMMAND demi-network-tests)
  add_test(NAME demi-network-two-client-tests COMMAND demi-network-two-client-tests)
  add_test(
    NAME demi-lua-server-tests
    COMMAND demi-lua-server-tests
      $<TARGET_FILE:demi>
      ${CMAKE_SOURCE_DIR}/examples/minimal_2d_android_server/demi.project.json
      ${mbedtls_SOURCE_DIR}/framework/data_files/server5.crt
      ${mbedtls_SOURCE_DIR}/framework/data_files/server5.key
      ${mbedtls_SOURCE_DIR}/framework/data_files/test-ca2.crt
      localhost
  )
endif()
add_test(NAME demi-terrain-asset-world-tests COMMAND demi-terrain-asset-world-tests)
add_test(NAME demi-terrain-asset-runtime-service-tests COMMAND demi-terrain-asset-runtime-service-tests)
add_test(NAME demi-terrain-asset-tests COMMAND demi-terrain-asset-tests)
add_test(NAME demi-foliage-tile-asset-tests COMMAND demi-foliage-tile-asset-tests)

add_test(NAME demi-hud-inspect-cli-tests
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/hud_inspect_cli_tests.py $<TARGET_FILE:demi>)

add_test(NAME demi-navigation-ground-package
  COMMAND demi package test ${CMAKE_SOURCE_DIR}/packages/sources/demi.navigation.ground)
set_tests_properties(demi-navigation-ground-package PROPERTIES LABELS "packages;navigation")

if(TARGET demi-desktop-test-commands-tests)
  add_test(NAME demi-desktop-test-commands-tests COMMAND demi-desktop-test-commands-tests)
endif()

if(TARGET demi-managed-process-tests)
  add_test(NAME demi-managed-process-tests COMMAND demi-managed-process-tests)
  set_tests_properties(demi-managed-process-tests PROPERTIES TIMEOUT 20)
endif()

add_test(NAME demi-performance-debug-configure-tests
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/performance_debug_configure_tests.py)

add_test(NAME demi-gltf-materials-tests COMMAND demi-gltf-materials-tests)

add_test(NAME demi-opaque-instance-plan-tests COMMAND demi-opaque-instance-plan-tests)

add_test(NAME demi-model-lod-generation-tests COMMAND demi-model-lod-generation-tests)

add_test(NAME demi-terrain-region-tests COMMAND demi-terrain-region-tests)

add_test(NAME demi-terrain-region-asset-tests COMMAND demi-terrain-region-asset-tests)

add_test(NAME demi-regional-terrain-morph-tests COMMAND demi-regional-terrain-morph-tests)
add_test(NAME demi-regional-terrain-streaming-tests COMMAND demi-regional-terrain-streaming-tests)

add_test(NAME demi-ui-layout-ownership-tests COMMAND demi-ui-layout-ownership-tests)
add_test(NAME demi-visibility-queries2d-tests COMMAND demi-visibility-queries2d-tests)
add_test(NAME demi-fog-of-war2d-tests COMMAND demi-fog-of-war2d-tests)

add_test(NAME demi-lua-script-reload-tests COMMAND demi-lua-script-reload-tests)
add_test(NAME demi-physics2d-hierarchy-joint-tests COMMAND demi-physics2d-hierarchy-joint-tests)

foreach(neural_test IN ITEMS neural-inference camera-observation2d episode-environment lua-camera2d lua-neural)
  add_test(NAME demi-${neural_test}-tests COMMAND demi-${neural_test}-tests)
  set_tests_properties(demi-${neural_test}-tests PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 120)
endforeach()
if(DEMI_BUILD_LEARNING)
  add_test(NAME demi-learning-bridge-tests
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/learning_bridge_tests.py")
  set_tests_properties(demi-learning-bridge-tests PROPERTIES
    ENVIRONMENT "PYTHONPATH=${CMAKE_SOURCE_DIR}/tools/learning:$<TARGET_FILE_DIR:_demi_learning>"
    TIMEOUT 180)
  add_test(NAME demi-learning-navigation-camera-tests
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/learning_navigation_camera_tests.py")
  set_tests_properties(demi-learning-navigation-camera-tests PROPERTIES
    ENVIRONMENT "PYTHONPATH=${CMAKE_SOURCE_DIR}/tools/learning:$<TARGET_FILE_DIR:_demi_learning>"
    LABELS "learning;gpu;camera" TIMEOUT 180)
  execute_process(COMMAND "${Python3_EXECUTABLE}" -c
    "import importlib.util; raise SystemExit(not all(importlib.util.find_spec(p) for p in ('torch', 'stable_baselines3', 'onnx', 'onnxruntime')))"
    RESULT_VARIABLE demi_training_dependencies_missing)
  if(NOT demi_training_dependencies_missing)
    add_test(NAME demi-learning-graph-tests
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/learning_graph_tests.py")
    set_tests_properties(demi-learning-graph-tests PROPERTIES
      ENVIRONMENT "PYTHONPATH=${CMAKE_SOURCE_DIR}/tools/learning"
      TIMEOUT 180)
    add_test(NAME demi-learning-audit-tests
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/learning_audit_tests.py")
    set_tests_properties(demi-learning-audit-tests PROPERTIES
      ENVIRONMENT "PYTHONPATH=${CMAKE_SOURCE_DIR}/tools/learning"
      TIMEOUT 180)
    foreach(training_pair IN ITEMS "recurrent|sb3_contrib" "masked|sb3_contrib" "world_model|torchrl")
      string(REPLACE "|" ";" training_parts "${training_pair}")
      list(GET training_parts 0 training_name)
      list(GET training_parts 1 training_module)
      execute_process(COMMAND "${Python3_EXECUTABLE}" -c
        "import importlib.util; raise SystemExit(importlib.util.find_spec('${training_module}') is None)"
        RESULT_VARIABLE demi_extra_training_dependency_missing)
      if(NOT demi_extra_training_dependency_missing)
        string(REPLACE "_" "-" training_test "${training_name}")
        add_test(NAME demi-learning-${training_test}-tests
          COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/learning_${training_name}_tests.py")
        set_tests_properties(demi-learning-${training_test}-tests PROPERTIES
          ENVIRONMENT "PYTHONPATH=${CMAKE_SOURCE_DIR}/tools/learning"
          TIMEOUT 180)
      endif()
    endforeach()
  endif()
endif()
add_test(NAME demi-linux-neural-runtime-tests COMMAND demi-linux-neural-runtime-tests)
add_test(NAME demi-neural-asset-tests COMMAND demi-neural-asset-tests)
set_tests_properties(demi-neural-asset-tests PROPERTIES
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 120)
