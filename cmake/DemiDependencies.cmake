# Third-party dependency configuration and platform-specific dependency options.
include(FetchContent)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

# Typed runtime component pools. Disable empty-type elision because the public
# component storage contract returns references even for empty marker values.
FetchContent_Declare(EnTT
  URL https://github.com/skypjack/entt/archive/refs/tags/v3.15.0.tar.gz
  URL_HASH SHA256=01466fcbf77618a79b62891510c0bbf25ac2804af5751c84982b413852234d66
)
FetchContent_MakeAvailable(EnTT)
target_compile_definitions(EnTT INTERFACE ENTT_NO_ETO)

if(NOT ANDROID)
  FetchContent_Declare(CLI11
    GIT_REPOSITORY https://github.com/CLIUtils/CLI11.git
    GIT_TAG 37bb6edc5317e99af72ef48405e65d9ca5218861
    GIT_SHALLOW FALSE)
  FetchContent_MakeAvailable(CLI11)
  FetchContent_Declare(imnodes
    GIT_REPOSITORY https://github.com/Nelarius/imnodes.git
    GIT_TAG eb36902c892548ef94f88f51ad7e7c9c7058a71c
    GIT_SUBMODULES ""
    # Compile with the editor's pinned ImGui sources, not a system ImGui package.
    SOURCE_SUBDIR demi-source-only)
  FetchContent_MakeAvailable(imnodes)
endif()

set(DEMI_RENDER_GENERATED_INCLUDE_DIR
  "${CMAKE_BINARY_DIR}/generated/render/include")
file(MAKE_DIRECTORY "${DEMI_RENDER_GENERATED_INCLUDE_DIR}")

if(POLICY CMP0169)
  cmake_policy(SET CMP0169 OLD)
endif()

# Header-only deterministic noise generator, FastNoiseLite 1.1.1 (MIT).
FetchContent_Declare(fastnoise_lite
  GIT_REPOSITORY https://github.com/Auburn/FastNoiseLite.git
  GIT_TAG 7ccfbc16eb1c932568f177d63a9ba51d89bbe516
)
FetchContent_GetProperties(fastnoise_lite)
if(NOT fastnoise_lite_POPULATED)
  FetchContent_Populate(fastnoise_lite)
endif()
add_library(demi-fastnoise INTERFACE)
target_include_directories(demi-fastnoise SYSTEM INTERFACE
  ${fastnoise_lite_SOURCE_DIR}/Cpp)

if(ANDROID)
  set(DEMI_ENABLE_MEDIA OFF CACHE BOOL "Disable FFmpeg media on Android v1" FORCE)
  if(NOT DEFINED ANDROID_NDK AND DEFINED CMAKE_ANDROID_NDK)
    set(ANDROID_NDK "${CMAKE_ANDROID_NDK}")
  endif()
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
endif()

FetchContent_Declare(sol2
  GIT_REPOSITORY https://github.com/ThePhD/sol2.git
  GIT_TAG c1f95a773c6f8f4fde8ca3efe872e7286afe4444
)
FetchContent_GetProperties(sol2)
if(NOT sol2_POPULATED)
  FetchContent_Populate(sol2)
endif()
add_library(sol2 INTERFACE)
add_library(sol2::sol2 ALIAS sol2)
target_include_directories(sol2 INTERFACE ${sol2_SOURCE_DIR}/include)

set(BOX2D_BUILD_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(BOX2D_BUILD_TESTBED OFF CACHE BOOL "" FORCE)
set(BOX2D_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(BOX2D_USER_SETTINGS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(box2d
  GIT_REPOSITORY https://github.com/erincatto/box2d.git
  GIT_TAG v2.4.1
)
FetchContent_MakeAvailable(box2d)

# Jolt is the maintained 3D simulation backend. Keep the public engine API
# isolated from Jolt types through PhysicsWorld3D.
set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)
set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(CROSS_PLATFORM_DETERMINISTIC ON CACHE BOOL "" FORCE)
set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(ENABLE_OBJECT_STREAM OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(JPH_USE_DX12 OFF CACHE BOOL "" FORCE)
set(JPH_USE_VK OFF CACHE BOOL "" FORCE)
set(JPH_USE_MTL OFF CACHE BOOL "" FORCE)
set(USE_AVX OFF CACHE BOOL "" FORCE)
set(USE_AVX2 OFF CACHE BOOL "" FORCE)
set(USE_AVX512 OFF CACHE BOOL "" FORCE)
FetchContent_Declare(JoltPhysics
  GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
  GIT_TAG v5.6.0
  SOURCE_SUBDIR Build
)
FetchContent_MakeAvailable(JoltPhysics)

FetchContent_Declare(miniaudio
  GIT_REPOSITORY https://github.com/mackron/miniaudio.git
  GIT_TAG 0.11.22
)
FetchContent_MakeAvailable(miniaudio)

FetchContent_Declare(nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG v3.11.3
)
FetchContent_MakeAvailable(nlohmann_json)

set(YAML_CPP_BUILD_CONTRIB OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(YAML_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(yaml-cpp
  GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
  GIT_TAG yaml-cpp-0.9.0
)
FetchContent_MakeAvailable(yaml-cpp)

# Unicode segmentation and validation live behind Demi's text contracts.  The
# dependency is deliberately backend-neutral and builds on both Linux and
# Android; renderers never call it directly.
set(UTF8PROC_INSTALL OFF CACHE BOOL "" FORCE)
set(UTF8PROC_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_Declare(utf8proc
  GIT_REPOSITORY https://github.com/JuliaStrings/utf8proc.git
  GIT_TAG v2.10.0
)
FetchContent_MakeAvailable(utf8proc)

# Production text shaping is backend-neutral. HarfBuzz handles OpenType
# shaping while SheenBidi resolves Unicode visual runs. Keep optional
# HarfBuzz subsystems disabled: Demi rasterizes atlas glyphs itself and both
# dependencies must remain practical for Android packages.
set(HB_BUILD_UTILS OFF CACHE BOOL "" FORCE)
set(HB_BUILD_SUBSET OFF CACHE BOOL "" FORCE)
set(HB_BUILD_RASTER OFF CACHE BOOL "" FORCE)
set(HB_BUILD_VECTOR OFF CACHE BOOL "" FORCE)
set(HB_BUILD_GPU OFF CACHE BOOL "" FORCE)
set(HB_HAVE_CAIRO OFF CACHE BOOL "" FORCE)
set(HB_HAVE_FREETYPE OFF CACHE BOOL "" FORCE)
set(HB_HAVE_GLIB OFF CACHE BOOL "" FORCE)
set(HB_HAVE_GRAPHITE2 OFF CACHE BOOL "" FORCE)
set(HB_HAVE_ICU OFF CACHE BOOL "" FORCE)
FetchContent_Declare(harfbuzz
  GIT_REPOSITORY https://github.com/harfbuzz/harfbuzz.git
  GIT_TAG 14.2.1
)
FetchContent_MakeAvailable(harfbuzz)

# FreeType handles variable-font outlines at runtime on desktop and Android.
# Keep shaping in HarfBuzz; avoid a circular optional FreeType/HarfBuzz link.
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
# DOWNLOAD_EXTRACT_TIMESTAMP was added in CMake 3.24; Android supports 3.22.
set(DEMI_FREETYPE_EXTRACT_OPTIONS "")
if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.24")
  set(DEMI_FREETYPE_EXTRACT_OPTIONS DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
endif()
FetchContent_Declare(freetype
  URL https://codeload.github.com/freetype/freetype/tar.gz/0a0221a1347e2f1e07c395263540026e9a0aa7c7
  URL_HASH SHA256=11cd478953fc1d382f20a233b8e2aed6c31b47cbf0568c4bdb3334bcc1550698
  ${DEMI_FREETYPE_EXTRACT_OPTIONS})
unset(DEMI_FREETYPE_EXTRACT_OPTIONS)
FetchContent_MakeAvailable(freetype)

set(SB_CONFIG_UNITY ON CACHE BOOL "" FORCE)
set(BUILD_GENERATOR OFF CACHE BOOL "" FORCE)
FetchContent_Declare(sheenbidi
  GIT_REPOSITORY https://github.com/Tehreer/SheenBidi.git
  GIT_TAG v3.0.0
)
FetchContent_MakeAvailable(sheenbidi)

set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(mbedtls
  GIT_REPOSITORY https://github.com/Mbed-TLS/mbedtls.git
  GIT_TAG v3.6.2
)
FetchContent_MakeAvailable(mbedtls)
include(DemiHttp)

FetchContent_Declare(lua
  GIT_REPOSITORY https://github.com/lua/lua.git
  GIT_TAG v5.4.7
)
FetchContent_GetProperties(lua)
if(NOT lua_POPULATED)
  FetchContent_Populate(lua)
endif()

function(add_demi_lua_static target)
  add_library(${target} STATIC
    ${lua_SOURCE_DIR}/lapi.c
    ${lua_SOURCE_DIR}/lauxlib.c
    ${lua_SOURCE_DIR}/lbaselib.c
    ${lua_SOURCE_DIR}/lcode.c
    ${lua_SOURCE_DIR}/lcorolib.c
    ${lua_SOURCE_DIR}/lctype.c
    ${lua_SOURCE_DIR}/ldblib.c
    ${lua_SOURCE_DIR}/ldebug.c
    ${lua_SOURCE_DIR}/ldo.c
    ${lua_SOURCE_DIR}/ldump.c
    ${lua_SOURCE_DIR}/lfunc.c
    ${lua_SOURCE_DIR}/lgc.c
    ${lua_SOURCE_DIR}/linit.c
    ${lua_SOURCE_DIR}/liolib.c
    ${lua_SOURCE_DIR}/llex.c
    ${lua_SOURCE_DIR}/lmathlib.c
    ${lua_SOURCE_DIR}/lmem.c
    ${lua_SOURCE_DIR}/loadlib.c
    ${lua_SOURCE_DIR}/lobject.c
    ${lua_SOURCE_DIR}/lopcodes.c
    ${lua_SOURCE_DIR}/loslib.c
    ${lua_SOURCE_DIR}/lparser.c
    ${lua_SOURCE_DIR}/lstate.c
    ${lua_SOURCE_DIR}/lstring.c
    ${lua_SOURCE_DIR}/lstrlib.c
    ${lua_SOURCE_DIR}/ltable.c
    ${lua_SOURCE_DIR}/ltablib.c
    ${lua_SOURCE_DIR}/ltm.c
    ${lua_SOURCE_DIR}/lundump.c
    ${lua_SOURCE_DIR}/lutf8lib.c
    ${lua_SOURCE_DIR}/lvm.c
    ${lua_SOURCE_DIR}/lzio.c
  )
  target_include_directories(${target} PUBLIC ${lua_SOURCE_DIR})
  target_compile_definitions(${target} PRIVATE LUA_USE_POSIX)
endfunction()

if(ANDROID)
  add_demi_lua_static(lua54)
else()
  add_demi_lua_static(demi-server-lua54)
endif()

# SDL owns platform windows, lifecycle, and input for the bgfx runtime. Keep it
# static so packaged Linux and Android games do not gain a second runtime
# deployment dependency.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
set(SDL_AUDIO OFF CACHE BOOL "" FORCE)
set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
set(SDL_GPU OFF CACHE BOOL "" FORCE)
set(SDL_RENDER OFF CACHE BOOL "" FORCE)
set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
set(SDL_DIALOG OFF CACHE BOOL "" FORCE)
set(SDL_TRAY OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
  URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.10/SDL3-3.4.10.tar.gz
  URL_HASH SHA256=12b34280415ec8418c864408b93d008a20a6530687ee613d60bfbd20411f2785
)
FetchContent_MakeAvailable(SDL3)

# bgfx is DemiEngine's graphics backend. Build only the shader compiler on
# hosts; all other bgfx tools and examples stay disabled.
if(ANDROID)
  set(BGFX_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
else()
  set(BGFX_BUILD_TOOLS ON CACHE BOOL "" FORCE)
endif()
set(BGFX_BUILD_TOOLS_SHADER ON CACHE BOOL "" FORCE)
set(BGFX_BUILD_TOOLS_BIN2C OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_TOOLS_GEOMETRY OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_TOOLS_TEXTURE OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BGFX_INSTALL OFF CACHE BOOL "" FORCE)
set(BGFX_CUSTOM_TARGETS OFF CACHE BOOL "" FORCE)
set(BGFX_CONFIG_MULTITHREADED ON CACHE BOOL "" FORCE)
FetchContent_Declare(bgfx
  GIT_REPOSITORY https://github.com/bkaradzic/bgfx.cmake.git
  GIT_TAG cc51d430dff56872f61df760e2d6dfa6ace095c1
  GIT_SUBMODULES_RECURSE TRUE
  # Android can destroy the native window between the WSI capability query and
  # swapchain creation; bgfx then aborts the process on VK_ERROR_SURFACE_LOST_KHR.
  # Patch swapchain recreation to retry on the next frame instead.
  PATCH_COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${FETCHCONTENT_BASE_DIR}/bgfx-src -P ${CMAKE_SOURCE_DIR}/cmake/patches/apply_bgfx_vk_surface_loss_retry.cmake
)
FetchContent_MakeAvailable(bgfx)
execute_process(COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${bgfx_SOURCE_DIR}
  -P ${CMAKE_SOURCE_DIR}/cmake/patches/apply_bgfx_vk_profile_scopes.cmake
  COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${bgfx_SOURCE_DIR}
  -P ${CMAKE_SOURCE_DIR}/cmake/patches/apply_bgfx_android_suboptimal.cmake
  COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${bgfx_SOURCE_DIR}
  -P ${CMAKE_SOURCE_DIR}/cmake/patches/apply_bgfx_vk_program_bindings.cmake
  COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${bgfx_SOURCE_DIR}
  -P ${CMAKE_SOURCE_DIR}/cmake/patches/apply_bgfx_vk_pipeline_ownership.cmake
  COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${bgfx_SOURCE_DIR}
  -P ${CMAKE_SOURCE_DIR}/cmake/patches/apply_bgfx_vk_swapchain_allocation.cmake
  COMMAND_ERROR_IS_FATAL ANY)
if(ANDROID AND CMAKE_CXX_FLAGS MATCHES "DEMI_ANDROID_PROFILE=1")
  target_compile_definitions(bgfx PRIVATE BGFX_CONFIG_PROFILER=1)
endif()
# bgfx itself needs bimg, but its optional offline image encoder/decoder
# libraries are not runtime dependencies and otherwise inflate every build.
set_target_properties(bimg_decode bimg_encode PROPERTIES EXCLUDE_FROM_ALL TRUE)

# The editor uses Dear ImGui's official docking branch (MIT; LICENSE.txt in the
# populated source). This commit matches the 1.92.8 texture API used by the
# pinned bgfx wrapper. Keep it desktop-only: shipped games do not depend on
# editor UI or docking.
if(NOT ANDROID)
  FetchContent_Declare(imgui_docking
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG c51f1a6e47b8b5b11ca13490c461842c96bc4ca2
  )
  FetchContent_GetProperties(imgui_docking)
  if(NOT imgui_docking_POPULATED)
    FetchContent_Populate(imgui_docking)
  endif()
endif()

option(DEMI_ENABLE_NETWORK "Enable optional ENet networking module" ON)
include(DemiAsyncDependencies)
option(DEMI_ENABLE_MEDIA "Enable FFmpeg-backed media module" ON)

if(DEMI_ENABLE_NETWORK)
  FetchContent_Declare(enet
    GIT_REPOSITORY https://github.com/lsalzman/enet.git
    GIT_TAG v1.3.18
  )
  FetchContent_MakeAvailable(enet)
endif()
