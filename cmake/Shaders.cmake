# Shaders.cmake -- bakes HLSL into C arrays at build time with the Windows SDK's DXC (plan: no shader is compiled at run time).
#
# Use from the CMakeLists.txt of any target that owns shaders:
#
#   include(Shaders)
#   kamata_shaders(my_target
#     INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/shaders        # more -I directories (src/ is always one)
#     SHARED_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/layout.h)  # every shader of the target depends on these
#   kamata_bake_shader(my_target ${CMAKE_CURRENT_SOURCE_DIR}/shaders/draw.hlsl main_vs vs_6_5 g_draw_vs)
#   kamata_bake_shader(my_target ${CMAKE_CURRENT_SOURCE_DIR}/shaders/draw.hlsl main_ps ps_6_5 g_draw_ps)
#
# Each entry point becomes a header <varname>.h (a `const unsigned char <varname>[]`) in the target's own output directory,
# which is added to the target's include path and its sources, so two targets cannot collide on a name and one include path
# serves any number of shaders. A header that HLSL and C++ both include (slots, sizes) is listed in SHARED_HEADERS; the
# HLSL files themselves are dependencies of their own entry points.
include_guard(GLOBAL)

# DXC from the Windows SDK (no download): needs dxil.dll beside it, which the SDK has.
if(NOT KAMATA_DXC)
  file(GLOB _kamata_dxc_candidates "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/bin/*/x64/dxc.exe")
  list(LENGTH _kamata_dxc_candidates _kamata_dxc_count)
  if(_kamata_dxc_count GREATER 0)
    list(SORT _kamata_dxc_candidates)
    list(REVERSE _kamata_dxc_candidates)
    list(GET _kamata_dxc_candidates 0 _kamata_dxc_newest)
    set(KAMATA_DXC "${_kamata_dxc_newest}" CACHE FILEPATH "DXC shader compiler (Windows SDK)")
  endif()
endif()
if(NOT KAMATA_DXC OR NOT EXISTS "${KAMATA_DXC}")
  message(FATAL_ERROR "dxc.exe not found. Install the Windows 10/11 SDK or set -DKAMATA_DXC=<path>.")
endif()
message(STATUS "DXC: ${KAMATA_DXC}")

# Declares the shader context of `target`: its output directory, the include directories and the headers its shaders share.
function(kamata_shaders target)
  cmake_parse_arguments(PARSE_ARGV 1 ARG "" "" "INCLUDE_DIRS;SHARED_HEADERS")
  set(out_dir "${CMAKE_CURRENT_BINARY_DIR}/shaders/${target}")
  file(MAKE_DIRECTORY "${out_dir}")
  set_target_properties(${target} PROPERTIES
    KAMATA_SHADER_OUT_DIR "${out_dir}"
    KAMATA_SHADER_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/src;${ARG_INCLUDE_DIRS}"
    KAMATA_SHADER_SHARED_HEADERS "${ARG_SHARED_HEADERS};${CMAKE_SOURCE_DIR}/src/rhi/heap_spaces.h;${CMAKE_SOURCE_DIR}/src/rhi/shaders/rhi_heap.hlsli")
  target_include_directories(${target} PRIVATE "${out_dir}")
endfunction()

# Bakes one entry point of `hlsl` for `profile` (vs_6_5, ps_6_5, cs_6_5, ...) into <varname>.h and adds it to `target`. `DXC_ARGS <arg>...` after the fixed arguments are more
# arguments for DXC (for example `-Gis`, IEEE strictness: no fused multiply-add and no reordering, for a shader whose floats must equal the CPU's bit for bit).
function(kamata_bake_shader target hlsl entry profile varname)
  cmake_parse_arguments(PARSE_ARGV 5 ARG "" "" "DXC_ARGS")
  get_target_property(out_dir ${target} KAMATA_SHADER_OUT_DIR)
  if(NOT out_dir)
    message(FATAL_ERROR "kamata_bake_shader: call kamata_shaders(${target} ...) first")
  endif()
  get_target_property(include_dirs ${target} KAMATA_SHADER_INCLUDE_DIRS)
  get_target_property(shared_headers ${target} KAMATA_SHADER_SHARED_HEADERS)
  set(include_args "")
  foreach(dir IN LISTS include_dirs)
    if(dir)
      list(APPEND include_args -I "${dir}")
    endif()
  endforeach()
  set(output "${out_dir}/${varname}.h")
  add_custom_command(
    OUTPUT "${output}"
    COMMAND ${KAMATA_DXC} -nologo -HV 2021 -E ${entry} -T ${profile} ${ARG_DXC_ARGS} ${include_args} -Fh "${output}" -Vn ${varname} "${hlsl}"
    DEPENDS "${hlsl}" ${shared_headers}
    COMMENT "DXC ${varname} (${profile})"
    VERBATIM)
  target_sources(${target} PRIVATE "${output}")
endfunction()
