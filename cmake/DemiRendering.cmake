# Built-in shader generation and backend-neutral bgfx renderer libraries.
set(DEMI_BGFX_BUILTIN_SHADER_DIR
  "${CMAKE_BINARY_DIR}/generated/demi/runtime/render/shaders")
set(DEMI_BGFX_SHADER_SOURCE_DIR
  "${CMAKE_SOURCE_DIR}/src/demi/runtime/render/bgfx3d/shaders")
set(DEMI_BGFX_SHADER_INCLUDE_DIR "${bgfx_SOURCE_DIR}/bgfx/src")
if(DEMI_HOST_SHADERC)
  if(NOT EXISTS "${DEMI_HOST_SHADERC}")
    message(FATAL_ERROR
      "DEMI_HOST_SHADERC does not name an existing executable: ${DEMI_HOST_SHADERC}")
  endif()
  set(DEMI_SHADERC_EXECUTABLE "${DEMI_HOST_SHADERC}")
  set(DEMI_SHADERC_DEPENDENCY "${DEMI_HOST_SHADERC}")
elseif(ANDROID)
  if(NOT DEMI_HOST_SHADERC AND DEFINED ENV{DEMI_HOST_SHADERC})
    set(DEMI_HOST_SHADERC "$ENV{DEMI_HOST_SHADERC}")
  endif()
  if(NOT DEMI_HOST_SHADERC)
    set(DEMI_HOST_SHADERC
      "${CMAKE_SOURCE_DIR}/build/linux-debug/_deps/bgfx-build/cmake/bgfx/shaderc")
  endif()
  if(NOT EXISTS "${DEMI_HOST_SHADERC}")
    message(FATAL_ERROR
      "Android shader cooking needs a host shaderc executable. Build the "
      "linux-debug shaderc target or configure -DDEMI_HOST_SHADERC=/path/to/shaderc.")
  endif()
  set(DEMI_SHADERC_EXECUTABLE "${DEMI_HOST_SHADERC}")
  set(DEMI_SHADERC_DEPENDENCY "${DEMI_HOST_SHADERC}")
else()
  set(DEMI_SHADERC_EXECUTABLE "$<TARGET_FILE:shaderc>")
  set(DEMI_SHADERC_DEPENDENCY shaderc)
endif()
set(DEMI_BGFX_BUILTIN_SHADER_HEADERS
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_directional_glsl.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_directional_essl.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_directional_spv.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_skinned_spv.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_lit_glsl.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_lit_glsl.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_lit_essl.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_lit_essl.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_lit_spv.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_lit_spv.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_lit_instanced_glsl.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_lit_instanced_essl.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_lit_instanced_spv.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_post_process_glsl.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_post_process_glsl.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_post_process_essl.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_post_process_essl.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_post_process_spv.h"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_post_process_spv.h")
add_custom_command(
  OUTPUT ${DEMI_BGFX_BUILTIN_SHADER_HEADERS}
  COMMAND "${CMAKE_COMMAND}" -E make_directory
    "${DEMI_BGFX_BUILTIN_SHADER_DIR}"
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_lit.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_directional_glsl.h"
    --type fragment --platform linux -p 140 --define DEMI_DIRECTIONAL_ONLY=1
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c fs_demi_directional_glsl
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_lit.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_directional_essl.h"
    --type fragment --platform android -p 100_es --define DEMI_DIRECTIONAL_ONLY=1
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c fs_demi_directional_essl
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_lit.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_directional_spv.h"
    --type fragment --platform linux -p spirv --define DEMI_DIRECTIONAL_ONLY=1
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c fs_demi_directional_spv
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_skinned.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_skinned_spv.h"
    --type vertex --platform linux -p spirv
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c vs_demi_skinned_spv
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_lit.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_lit_glsl.h"
    --type vertex --platform linux -p 140
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c vs_demi_lit_glsl
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_lit.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_lit_glsl.h"
    --type fragment --platform linux -p 140
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c fs_demi_lit_glsl
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_lit.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_lit_essl.h"
    --type vertex --platform android -p 100_es
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c vs_demi_lit_essl
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_lit.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_lit_essl.h"
    --type fragment --platform android -p 100_es
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c fs_demi_lit_essl
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_lit.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_lit_spv.h"
    --type vertex --platform linux -p spirv
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c vs_demi_lit_spv
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_lit.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_lit_spv.h"
    --type fragment --platform linux -p spirv
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c fs_demi_lit_spv
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_lit_instanced.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_lit_instanced_glsl.h"
    --type vertex --platform linux -p 140
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c vs_demi_lit_instanced_glsl
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_lit_instanced.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_lit_instanced_essl.h"
    --type vertex --platform android -p 100_es
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c vs_demi_lit_instanced_essl
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_lit_instanced.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_lit_instanced_spv.h"
    --type vertex --platform linux -p spirv
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c vs_demi_lit_instanced_spv
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_post_process.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_post_process_glsl.h"
    --type vertex --platform linux -p 140
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c vs_demi_post_process_glsl
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_post_process.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_post_process_glsl.h"
    --type fragment --platform linux -p 140
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c fs_demi_post_process_glsl
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_post_process.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_post_process_essl.h"
    --type vertex --platform android -p 100_es
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c vs_demi_post_process_essl
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_post_process.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_post_process_essl.h"
    --type fragment --platform android -p 100_es
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c fs_demi_post_process_essl
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_post_process.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/vs_demi_post_process_spv.h"
    --type vertex --platform linux -p spirv
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c vs_demi_post_process_spv
  COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_post_process.sc"
    -o "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_post_process_spv.h"
    --type fragment --platform linux -p spirv
    --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
    -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c fs_demi_post_process_spv
  DEPENDS ${DEMI_SHADERC_DEPENDENCY}
        "${DEMI_PERFORMANCE_DEBUG_SHADER_HEADER}"
    "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_skinned.sc"
    "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_lit.sc"
    "${DEMI_BGFX_SHADER_SOURCE_DIR}/mesh_wind.sh"
    "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_lit.sc"
    "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_surface_lighting.sh"
    "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_shadow_receiver.sh"
    "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_terrain_material.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_terrain_blending.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_terrain_mapped.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_terrain_normal_frame.sh"
    "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_lit_instanced.sc"
    "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_post_process.sc"
    "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_post_process.sc"
    "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_underwater.sh"
    "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
  VERBATIM)

# Panorama background uses the same portable shader toolchain as scene meshes.
foreach(variant glsl essl spv)
  if(variant STREQUAL "glsl")
    set(sky_profile 120)
    set(sky_platform linux)
  elseif(variant STREQUAL "essl")
    set(sky_profile 100_es)
    set(sky_platform android)
  else()
    set(sky_profile spirv)
    set(sky_platform linux)
  endif()
  foreach(stage vs fs)
    if(stage STREQUAL "vs")
      set(sky_stage vertex)
    else()
      set(sky_stage fragment)
    endif()
    set(sky_header "${DEMI_BGFX_BUILTIN_SHADER_DIR}/${stage}_demi_sky_${variant}.h")
    add_custom_command(OUTPUT "${sky_header}"
      COMMAND ${CMAKE_COMMAND} -E make_directory "${DEMI_BGFX_BUILTIN_SHADER_DIR}"
      COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/${stage}_demi_sky.sc"
        -o "${sky_header}" --type ${sky_stage} --platform ${sky_platform} -p ${sky_profile}
        --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
        -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" --bin2c ${stage}_demi_sky_${variant}
      DEPENDS ${DEMI_SHADERC_DEPENDENCY}
        "${DEMI_PERFORMANCE_DEBUG_SHADER_HEADER}"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/${stage}_demi_sky.sc"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
      VERBATIM)
    list(APPEND DEMI_BGFX_BUILTIN_SHADER_HEADERS "${sky_header}")
  endforeach()
endforeach()


# Height-displaced instanced terrain requires modern vertex texture sampling.
# Older device paths keep the ordinary mesh shader programs above.
foreach(terrain_variant glsl essl spv)
  if(terrain_variant STREQUAL "glsl")
    set(terrain_profile 150)
    set(terrain_platform linux)
  elseif(terrain_variant STREQUAL "essl")
    set(terrain_profile 300_es)
    set(terrain_platform android)
  else()
    set(terrain_profile spirv)
    set(terrain_platform linux)
  endif()
  foreach(terrain_program vs_demi_terrain fs_demi_terrain fs_demi_terrain_directional
      fs_demi_terrain_mapped fs_demi_terrain_mapped_directional
      fs_demi_terrain_mapped_opaque fs_demi_terrain_mapped_opaque_directional)
    set(terrain_defines)
    if(terrain_program STREQUAL "vs_demi_terrain")
      set(terrain_stage vertex)
      set(terrain_source vs_demi_terrain.sc)
    else()
      set(terrain_stage fragment)
      set(terrain_source fs_demi_terrain.sc)
      if(terrain_program MATCHES "directional$")
        set(terrain_defines --define DEMI_DIRECTIONAL_ONLY=1)
      endif()
      if(terrain_program MATCHES "mapped")
        set(terrain_source fs_demi_terrain_mapped.sc)
      endif()
      if(terrain_program MATCHES "mapped_opaque")
        set(terrain_source "${terrain_program}.sc")
        set(terrain_defines)
      endif()
    endif()
    set(terrain_symbol "${terrain_program}_${terrain_variant}")
    set(terrain_header "${DEMI_BGFX_BUILTIN_SHADER_DIR}/${terrain_symbol}.h")
    add_custom_command(OUTPUT "${terrain_header}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${DEMI_BGFX_BUILTIN_SHADER_DIR}"
      COMMAND "${DEMI_SHADERC_EXECUTABLE}"
        -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/${terrain_source}"
        -o "${terrain_header}" --type ${terrain_stage}
        --platform ${terrain_platform} -p ${terrain_profile} ${terrain_defines}
        --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
        -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" -i "${DEMI_BGFX_SHADER_SOURCE_DIR}"
        --bin2c ${terrain_symbol}
      DEPENDS ${DEMI_SHADERC_DEPENDENCY}
        "${DEMI_PERFORMANCE_DEBUG_SHADER_HEADER}"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/${terrain_source}"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_surface_lighting.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_shadow_receiver.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_terrain_material.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_terrain_blending.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_terrain_mapped.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_terrain_normal_frame.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
      VERBATIM)
    list(APPEND DEMI_BGFX_BUILTIN_SHADER_HEADERS "${terrain_header}")
  endforeach()
endforeach()

# Shared PBR surfaces use the existing mesh vertex programs. Keep the fragment
# variants separate so ordinary untextured materials retain the cheaper path.
foreach(pbr_variant glsl essl spv)
  if(pbr_variant STREQUAL "glsl")
    set(pbr_profile 120)
    set(pbr_platform linux)
  elseif(pbr_variant STREQUAL "essl")
    set(pbr_profile 100_es)
    set(pbr_platform android)
  else()
    set(pbr_profile spirv)
    set(pbr_platform linux)
  endif()
  foreach(pbr_program fs_demi_pbr fs_demi_pbr_directional)
    set(pbr_defines)
    if(pbr_program STREQUAL "fs_demi_pbr_directional")
      set(pbr_defines --define DEMI_DIRECTIONAL_ONLY=1)
    endif()
    set(pbr_symbol "${pbr_program}_${pbr_variant}")
    set(pbr_header "${DEMI_BGFX_BUILTIN_SHADER_DIR}/${pbr_symbol}.h")
    add_custom_command(OUTPUT "${pbr_header}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${DEMI_BGFX_BUILTIN_SHADER_DIR}"
      COMMAND "${DEMI_SHADERC_EXECUTABLE}"
        -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_pbr.sc"
        -o "${pbr_header}" --type fragment
        --platform ${pbr_platform} -p ${pbr_profile} ${pbr_defines}
        --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
        -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}" -i "${DEMI_BGFX_SHADER_SOURCE_DIR}"
        --bin2c ${pbr_symbol}
      DEPENDS ${DEMI_SHADERC_DEPENDENCY}
        "${DEMI_PERFORMANCE_DEBUG_SHADER_HEADER}"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/fs_demi_pbr.sc"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_surface_lighting.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_pbr_material.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_shadow_receiver.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
      VERBATIM)
    list(APPEND DEMI_BGFX_BUILTIN_SHADER_HEADERS "${pbr_header}")
  endforeach()
endforeach()

# Voxel bricks need fragment depth and the modern portable shader profiles.
foreach(variant glsl essl spv)
  if(variant STREQUAL "glsl")
    set(foliage_profile 150)
    set(foliage_platform linux)
  elseif(variant STREQUAL "essl")
    set(foliage_profile 300_es)
    set(foliage_platform android)
  else()
    set(foliage_profile spirv)
    set(foliage_platform linux)
  endif()
  foreach(program vs_demi_foliage vs_demi_foliage_instanced fs_demi_foliage fs_demi_foliage_mrt)
    set(source "${program}.sc")
    set(defines "")
    set(type vertex)
    if(program MATCHES "^fs_")
      set(type fragment)
    endif()
    if(program STREQUAL "fs_demi_foliage_mrt")
      set(source fs_demi_foliage.sc)
      set(defines "--define;DEMI_ANALYTIC_DEPTH_OUTPUT=1")
    endif()
    set(symbol "${program}_${variant}")
    set(header "${DEMI_BGFX_BUILTIN_SHADER_DIR}/${symbol}.h")
    add_custom_command(OUTPUT "${header}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${DEMI_BGFX_BUILTIN_SHADER_DIR}"
      COMMAND "${DEMI_SHADERC_EXECUTABLE}" -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/${source}"
        -o "${header}" --type ${type} --platform ${foliage_platform} -p ${foliage_profile}
        ${defines} --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
        -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}"
        -i "${DEMI_BGFX_SHADER_SOURCE_DIR}" --bin2c ${symbol}
      DEPENDS ${DEMI_SHADERC_DEPENDENCY} "${DEMI_PERFORMANCE_DEBUG_SHADER_HEADER}"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/${source}"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/foliage_vertex.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_foliage_volume.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_surface_lighting.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_shadow_receiver.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
      VERBATIM)
    list(APPEND DEMI_BGFX_BUILTIN_SHADER_HEADERS "${header}")
  endforeach()
endforeach()

# Water uses explicit opaque snapshots and modern portable fragment operations.
foreach(water_variant glsl essl spv)
  if(water_variant STREQUAL "glsl")
    set(water_profile 150)
    set(water_platform linux)
  elseif(water_variant STREQUAL "essl")
    set(water_profile 300_es)
    set(water_platform android)
  else()
    set(water_profile spirv)
    set(water_platform linux)
  endif()
  foreach(water_stage vs fs)
    if(water_stage STREQUAL "vs")
      set(water_type vertex)
    else()
      set(water_type fragment)
    endif()
    set(water_symbol "${water_stage}_demi_water_${water_variant}")
    set(water_header "${DEMI_BGFX_BUILTIN_SHADER_DIR}/${water_symbol}.h")
    add_custom_command(OUTPUT "${water_header}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${DEMI_BGFX_BUILTIN_SHADER_DIR}"
      COMMAND "${DEMI_SHADERC_EXECUTABLE}"
        -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/${water_stage}_demi_water.sc"
        -o "${water_header}" --type ${water_type}
        --platform ${water_platform} -p ${water_profile}
        --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/water_varying.def.sc"
        -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_BGFX_SHADER_SOURCE_DIR}"
        --bin2c ${water_symbol}
      DEPENDS ${DEMI_SHADERC_DEPENDENCY}
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/${water_stage}_demi_water.sc"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_water_optics.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/water_varying.def.sc"
      VERBATIM)
    list(APPEND DEMI_BGFX_BUILTIN_SHADER_HEADERS "${water_header}")
  endforeach()
endforeach()

# Analytic optical depth shares the opaque material evaluation and coverage.
# Only the multisample resolve requires GLES 3.1; MRT materials use GLES 3.0.
foreach(variant glsl essl spv)
  if(variant STREQUAL "glsl")
    set(mrt_profile 150)
    set(resolve_profile 150)
    set(mrt_platform linux)
  elseif(variant STREQUAL "essl")
    set(mrt_profile 300_es)
    set(resolve_profile 310_es)
    set(mrt_platform android)
  else()
    set(mrt_profile spirv)
    set(resolve_profile spirv)
    set(mrt_platform linux)
  endif()
  # GLES requires matching language versions across vertex/fragment stages.
  foreach(program lit lit_instanced skinned sky)
    set(symbol "vs_demi_${program}_mrt_${variant}")
    set(header "${DEMI_BGFX_BUILTIN_SHADER_DIR}/${symbol}.h")
    add_custom_command(OUTPUT "${header}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${DEMI_BGFX_BUILTIN_SHADER_DIR}"
      COMMAND "${DEMI_SHADERC_EXECUTABLE}"
        -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_${program}.sc"
        -o "${header}" --type vertex --platform ${mrt_platform} -p ${mrt_profile}
        --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
        -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}"
        -i "${DEMI_BGFX_SHADER_SOURCE_DIR}" --bin2c ${symbol}
      DEPENDS ${DEMI_SHADERC_DEPENDENCY} "${DEMI_PERFORMANCE_DEBUG_SHADER_HEADER}"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/vs_demi_${program}.sc"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/mesh_wind.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
      VERBATIM)
    list(APPEND DEMI_BGFX_BUILTIN_SHADER_HEADERS "${header}")
  endforeach()
  foreach(program lit directional pbr pbr_directional terrain terrain_directional
      terrain_mapped terrain_mapped_directional terrain_mapped_opaque
      terrain_mapped_opaque_directional sky linear_depth_resolve)
    set(source "fs_demi_${program}.sc")
    set(defines DEMI_ANALYTIC_DEPTH_OUTPUT=1)
    set(profile "${mrt_profile}")
    set(symbol "fs_demi_${program}_mrt_${variant}")
    if(program STREQUAL "directional")
      set(source fs_demi_lit.sc)
      string(APPEND defines ";DEMI_DIRECTIONAL_ONLY=1")
    elseif(program STREQUAL "pbr_directional")
      set(source fs_demi_pbr.sc)
      string(APPEND defines ";DEMI_DIRECTIONAL_ONLY=1")
    elseif(program STREQUAL "terrain_directional")
      set(source fs_demi_terrain.sc)
      string(APPEND defines ";DEMI_DIRECTIONAL_ONLY=1")
    elseif(program STREQUAL "terrain_mapped_directional")
      set(source fs_demi_terrain_mapped.sc)
      string(APPEND defines ";DEMI_DIRECTIONAL_ONLY=1")
    elseif(program STREQUAL "linear_depth_resolve")
      set(defines DEMI_LINEAR_DEPTH_RESOLVE=1)
      set(profile "${resolve_profile}")
      set(symbol "fs_demi_linear_depth_resolve_${variant}")
    endif()
    set(header "${DEMI_BGFX_BUILTIN_SHADER_DIR}/${symbol}.h")
    add_custom_command(OUTPUT "${header}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${DEMI_BGFX_BUILTIN_SHADER_DIR}"
      COMMAND "${DEMI_SHADERC_EXECUTABLE}"
        -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/${source}"
        -o "${header}" --type fragment --platform ${mrt_platform} -p ${profile}
        --define "${defines}"
        --varyingdef "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
        -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" -i "${DEMI_PERFORMANCE_DEBUG_GENERATED_DIR}"
        -i "${DEMI_BGFX_SHADER_SOURCE_DIR}" --bin2c ${symbol}
      DEPENDS ${DEMI_SHADERC_DEPENDENCY} "${DEMI_PERFORMANCE_DEBUG_SHADER_HEADER}"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/${source}"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_surface_lighting.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_shadow_receiver.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_pbr_material.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_terrain_material.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_terrain_mapped.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_terrain_blending.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/demi_terrain_normal_frame.sh"
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/varying.def.sc"
      VERBATIM)
    list(APPEND DEMI_BGFX_BUILTIN_SHADER_HEADERS "${header}")
  endforeach()
endforeach()

# GPU instance compute passes: clear counter, cull/compact source records into
# visible instance data plus an indirect draw command, and build an indirect
# command from a device-resident count.
foreach(compute_program cs_demi_instance_clear cs_demi_instance_cull
    cs_demi_instance_indirect)
  foreach(compute_variant glsl essl spv)
    if(compute_variant STREQUAL "glsl")
      set(compute_profile 430)
      set(compute_platform linux)
    elseif(compute_variant STREQUAL "essl")
      set(compute_profile 310_es)
      set(compute_platform android)
    else()
      set(compute_profile spirv)
      set(compute_platform linux)
    endif()
    set(compute_symbol "${compute_program}_${compute_variant}")
    set(compute_header "${DEMI_BGFX_BUILTIN_SHADER_DIR}/${compute_symbol}.h")
    add_custom_command(OUTPUT "${compute_header}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${DEMI_BGFX_BUILTIN_SHADER_DIR}"
      COMMAND "${DEMI_SHADERC_EXECUTABLE}"
        -f "${DEMI_BGFX_SHADER_SOURCE_DIR}/${compute_program}.sc"
        -o "${compute_header}" --type compute
        --platform ${compute_platform} -p ${compute_profile}
        -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}"
        --bin2c ${compute_symbol}
      DEPENDS ${DEMI_SHADERC_DEPENDENCY}
        "${DEMI_BGFX_SHADER_SOURCE_DIR}/${compute_program}.sc"
      VERBATIM)
    list(APPEND DEMI_BGFX_BUILTIN_SHADER_HEADERS "${compute_header}")
  endforeach()
endforeach()

# The fog program consumes geometry/discovery data and shades screen pixels on the GPU.
foreach(variant IN ITEMS glsl essl spv)
  if(variant STREQUAL "glsl")
    set(fog_platform linux)
    set(fog_profile 140)
  elseif(variant STREQUAL "essl")
    set(fog_platform android)
    set(fog_profile 100_es)
  else()
    set(fog_platform linux)
    set(fog_profile spirv)
  endif()
  set(fog_header "${DEMI_BGFX_BUILTIN_SHADER_DIR}/fs_demi_fog_${variant}.h")
  add_custom_command(OUTPUT "${fog_header}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${DEMI_BGFX_BUILTIN_SHADER_DIR}"
    COMMAND "${DEMI_SHADERC_EXECUTABLE}"
      -f "${CMAKE_SOURCE_DIR}/src/demi/runtime/render/bgfx2d/shaders/fs_demi_fog.sc"
      -o "${fog_header}" --type fragment --platform ${fog_platform} -p ${fog_profile}
      --varyingdef "${bgfx_SOURCE_DIR}/bgfx/examples/common/imgui/varying.def.sc"
      -i "${DEMI_BGFX_SHADER_INCLUDE_DIR}" --bin2c fs_demi_fog_${variant}
    DEPENDS ${DEMI_SHADERC_DEPENDENCY}
      "${CMAKE_SOURCE_DIR}/src/demi/runtime/render/bgfx2d/shaders/fs_demi_fog.sc"
    VERBATIM)
  list(APPEND DEMI_BGFX_BUILTIN_SHADER_HEADERS "${fog_header}")
endforeach()


add_library(demi-graphics-bgfx STATIC
  ${DEMI_BGFX_BUILTIN_SHADER_HEADERS}
  "${DEMI_RENDER_GENERATED_INCLUDE_DIR}/demi/runtime/render/InterFontData.h"
  src/demi/runtime/render/backend/DefaultFont.cpp
  src/demi/runtime/render/backend/GraphicsDevice.cpp
  src/demi/runtime/render/backend/BgfxGraphicsDevice.cpp
  src/demi/runtime/render/backend/BgfxProfileCallback.cpp
  src/demi/runtime/render/backend/BgfxGpuResources.cpp
  src/demi/runtime/render/backend/BgfxRenderCommands.cpp
  src/demi/runtime/render/backend/BgfxFrameSerial.cpp
  src/demi/runtime/render/backend/BgfxInstanceBufferPool.cpp
  src/demi/runtime/render/backend/RenderCommands.cpp
  src/demi/runtime/render/backend/BgfxDrawBindings.cpp
  src/demi/runtime/render/backend/BgfxVertexLayout.cpp
  src/demi/runtime/render/backend/CookedShaderLibrary.cpp
  src/demi/runtime/render/backend/Canvas2D.cpp
  src/demi/runtime/render/backend/FontAtlas2D.cpp
  src/demi/runtime/render/backend/StbFontCompatibility.cpp
  src/demi/runtime/render/backend/GifDecoder2D.cpp
  src/demi/runtime/render/backend/ImageDecoder2D.cpp
  src/demi/runtime/render/backend/ImageMipmaps2D.cpp
  src/demi/runtime/render/backend/ImageResize2D.cpp
  src/demi/runtime/render/backend/QuadBatch.cpp
  src/demi/runtime/render/backend/RenderAssetLoading.cpp
  src/demi/runtime/render/backend/TextureLibrary2D.cpp
)
add_custom_command(
  OUTPUT
    "${DEMI_RENDER_GENERATED_INCLUDE_DIR}/demi/runtime/render/InterFontData.h"
  COMMAND "${CMAKE_COMMAND}"
    -DINPUT=${CMAKE_SOURCE_DIR}/fonts/Inter/Inter-VariableFont_opsz,wght.ttf
    -DOUTPUT=${DEMI_RENDER_GENERATED_INCLUDE_DIR}/demi/runtime/render/InterFontData.h
    -DSYMBOL=InterFontData
    -P "${CMAKE_SOURCE_DIR}/cmake/EmbedBinary.cmake"
  DEPENDS
    "${CMAKE_SOURCE_DIR}/fonts/Inter/Inter-VariableFont_opsz,wght.ttf"
    "${CMAKE_SOURCE_DIR}/cmake/EmbedBinary.cmake"
  VERBATIM)
target_include_directories(demi-graphics-bgfx PUBLIC src)
target_include_directories(demi-graphics-bgfx PRIVATE
  "${DEMI_RENDER_GENERATED_INCLUDE_DIR}"
  "${DEMI_BGFX_BUILTIN_SHADER_DIR}"
  "${bgfx_SOURCE_DIR}/bgfx/examples/common/imgui"
  "${bgfx_SOURCE_DIR}/bgfx/examples/17-drawstress"
  "${bgfx_SOURCE_DIR}/bgfx/3rdparty/stb"
  "${bgfx_SOURCE_DIR}/bimg/3rdparty/stb"
  "${bgfx_SOURCE_DIR}/bimg/3rdparty/lodepng"
  "${bgfx_SOURCE_DIR}/bx/include")
target_compile_features(demi-graphics-bgfx PUBLIC cxx_std_20)
target_link_libraries(demi-graphics-bgfx
  PUBLIC demi-core
  PRIVATE bgfx
  bimg_decode
  nlohmann_json::nlohmann_json)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(demi-graphics-bgfx PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_library(demi-render2d-bgfx STATIC
  src/demi/runtime/render/CameraObservation2D.cpp
  src/demi/runtime/render/bgfx2d/FogCanvasRenderer.cpp
  src/demi/runtime/render/BgfxRenderer2D.cpp
  src/demi/runtime/render/MaterialLibrary.cpp
  src/demi/runtime/render/ParticleSystem2D.cpp
  src/demi/runtime/render/backend/SvgDecoder2D.cpp
  src/demi/runtime/render/bgfx2d/ColliderCanvasRenderer.cpp
  src/demi/runtime/render/bgfx2d/DebugCanvasRenderer.cpp
  src/demi/runtime/render/bgfx2d/DebugLabelLayout2D.cpp
  src/demi/runtime/render/bgfx2d/IsoCanvasRenderer.cpp
  src/demi/runtime/render/bgfx2d/IsoSpriteVisual2D.cpp
  src/demi/runtime/render/bgfx2d/ParticleCanvasRenderer.cpp
  src/demi/runtime/render/bgfx2d/SpriteCanvasRenderer.cpp
  src/demi/runtime/render/bgfx2d/TilemapCanvasRenderer.cpp
  src/demi/runtime/render/bgfx2d/UiCanvasRenderer.cpp)
target_include_directories(demi-render2d-bgfx PUBLIC src)
target_compile_features(demi-render2d-bgfx PUBLIC cxx_std_20)
target_link_libraries(demi-render2d-bgfx PUBLIC demi-core demi-graphics-bgfx)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(demi-render2d-bgfx PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_library(demi-render3d-bgfx STATIC
  src/demi/runtime/render/bgfx3d/DeformedMeshCache3D.cpp
  src/demi/runtime/render/BgfxRenderer3D.cpp
  src/demi/runtime/render/BgfxRenderer3DMeshes.cpp
  src/demi/runtime/render/BgfxRenderer3DOpaqueInstances.cpp
  src/demi/runtime/render/BgfxRenderer3DGpuInstances.cpp
  src/demi/runtime/render/bgfx3d/GpuInstanceCompaction3D.cpp
  src/demi/runtime/render/bgfx3d/GpuFarInstanceSources3D.cpp
  src/demi/runtime/render/BgfxRenderer3DAnalyticDepth.cpp
  src/demi/runtime/render/BgfxRenderer3DTerrain.cpp
  src/demi/runtime/render/BgfxRenderer3DPreparation.cpp
  src/demi/runtime/render/bgfx3d/TerrainDrawSelection3D.cpp
  src/demi/runtime/render/bgfx3d/TerrainPatchTopology3D.cpp
  src/demi/runtime/render/bgfx3d/TerrainGpuFieldData3D.cpp
  src/demi/runtime/render/bgfx3d/TerrainMaterialArrayData3D.cpp
  src/demi/runtime/render/bgfx3d/TerrainMaterialArraySource3D.cpp
  src/demi/runtime/render/bgfx3d/TerrainMaterialArrayCache3D.cpp
  src/demi/runtime/render/bgfx3d/TerrainMaterialResidency3D.cpp
  src/demi/runtime/render/bgfx3d/TerrainGpuFieldCache3D.cpp
  src/demi/runtime/render/bgfx3d/TerrainPatchBatch3D.cpp
  src/demi/runtime/render/bgfx3d/TerrainCameraDemand3D.cpp
  src/demi/runtime/render/bgfx3d/TerrainGpuMeshCache3D.cpp
  src/demi/runtime/render/bgfx3d/MeshResourceRetention3D.cpp
  src/demi/runtime/render/bgfx3d/PreparedMeshDraw3D.cpp
  src/demi/runtime/render/bgfx3d/MeshPbrBindings3D.cpp
  src/demi/runtime/render/bgfx3d/MeshInstanceBatch3D.cpp
  src/demi/runtime/render/bgfx3d/PrimitiveSurfacePreparation3D.cpp
  src/demi/runtime/render/bgfx3d/MeshShadowSections3D.cpp
  src/demi/runtime/render/BgfxRenderer3DAssets.cpp
  src/demi/runtime/render/bgfx3d/ImportedModelMaterials3D.cpp
  src/demi/runtime/render/BgfxRenderer3DAnimation.cpp
  src/demi/runtime/render/BgfxRenderer3DDebris.cpp
  src/demi/runtime/render/BgfxRenderer3DModelLod.cpp
  src/demi/runtime/render/bgfx3d/DebugGeometry3D.cpp
  src/demi/runtime/render/bgfx3d/GpuMesh3D.cpp
  src/demi/runtime/render/bgfx3d/ReliefMeshCache3D.cpp
  src/demi/runtime/render/bgfx3d/GpuSkinnedMesh3D.cpp
  src/demi/runtime/render/bgfx3d/GpuSkinPalette3D.cpp
  src/demi/runtime/render/bgfx3d/MeshVertexPreparation3D.cpp
  src/demi/runtime/render/bgfx3d/MeshTransform3D.cpp
  src/demi/runtime/render/bgfx3d/PrimitiveCanvas3D.cpp
  src/demi/runtime/render/bgfx3d/PrimitiveMeshFactory3D.cpp
  src/demi/runtime/render/bgfx3d/SkyRenderer3D.cpp
  src/demi/runtime/render/bgfx3d/WaterSurfaceRenderer3D.cpp
  src/demi/runtime/render/bgfx3d/UnderwaterCamera3D.cpp
  src/demi/runtime/render/bgfx3d/OpaqueSceneCapture3D.cpp
  src/demi/runtime/render/BgfxRenderer3DWater.cpp
  src/demi/runtime/render/bgfx3d/PostProcessRenderer3D.cpp
  src/demi/runtime/render/bgfx3d/DirectionalShadow3D.cpp
  src/demi/runtime/render/bgfx3d/ShadowCascadeLayout3D.cpp
  src/demi/runtime/render/bgfx3d/ShadowCasterHull3D.cpp
  src/demi/runtime/render/bgfx3d/ParticleBillboardRenderer3D.cpp
  src/demi/runtime/render/bgfx3d/SceneLightBuffer3D.cpp
  src/demi/runtime/render/bgfx3d/SceneLighting3D.cpp
  src/demi/runtime/render/bgfx3d/SceneVisibility3D.cpp
  src/demi/runtime/render/bgfx3d/FoliageVoxelVolume3D.cpp
  src/demi/runtime/render/bgfx3d/FoliageTileHierarchy3D.cpp
  src/demi/runtime/render/bgfx3d/FoliageVolumeRenderer3D.cpp
  src/demi/runtime/render/bgfx3d/FoliageVoxelBrick3D.cpp
  src/demi/runtime/render/bgfx3d/FoliageBrickAtlas3D.cpp
  src/demi/runtime/render/bgfx3d/FoliageBrickBindings3D.cpp
  src/demi/runtime/render/bgfx3d/MeshInstancePreparation3D.cpp
  src/demi/runtime/render/bgfx3d/WorldTextProjection3D.cpp
)
target_include_directories(demi-render3d-bgfx PUBLIC src)
target_compile_features(demi-render3d-bgfx PUBLIC cxx_std_20)
target_link_libraries(demi-render3d-bgfx
  PUBLIC demi-core demi-render2d-bgfx demi-graphics-bgfx)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(demi-render3d-bgfx PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(demi-core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(NOT ANDROID)
  find_package(PkgConfig QUIET)

  if(PkgConfig_FOUND)
    pkg_check_modules(LUA54 QUIET IMPORTED_TARGET lua5.4)
    pkg_check_modules(RSVG QUIET IMPORTED_TARGET librsvg-2.0>=2.52)
    if(DEMI_ENABLE_MEDIA)
      pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil libswscale)
    endif()
  endif()
endif()

if(DEMI_ENABLE_MEDIA AND NOT TARGET PkgConfig::FFMPEG)
  message(FATAL_ERROR "DEMI_ENABLE_MEDIA requires FFmpeg development packages: libavformat, libavcodec, libavutil, and libswscale.")
endif()

if(TARGET PkgConfig::RSVG)
  target_link_libraries(demi-render2d-bgfx PRIVATE PkgConfig::RSVG)
  target_compile_definitions(demi-render2d-bgfx PRIVATE DEMI_HAS_RSVG=1)
else()
  target_compile_definitions(demi-render2d-bgfx PRIVATE DEMI_HAS_RSVG=0)
endif()
