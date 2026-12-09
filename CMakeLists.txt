cmake_minimum_required(VERSION 3.25)
project(Kamata LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT WIN32)
  message(FATAL_ERROR "Kamata's first version is Windows PC only (plan, section 8, Later ports).")
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
include(KamataCompilerRules)
include(KamataTreeNames)
include(WinPix)

option(KAMATA_BUILD_HOST "Build the SDL3 host shell (fetches SDL3 on first configure)" ON)
option(KAMATA_TRACY "Vendored Tracy profiler (CPU and GPU zones); off in release builds" OFF)
option(KAMATA_PIX "WinPixEventRuntime: PIX markers on named GPU scopes (fetched on demand); off in release builds" OFF)
option(KAMATA_SANITIZE "MSVC AddressSanitizer on tests and tools (no x64 UBSan runtime on this PC)" OFF)

# The plain build: MSVC without the sanitiser (msvc-release, msvc-release-v0, msvc-debug, msvc-profile), not msvc-asan or clang-cl. Tests that give the same answer whatever
# built them are registered in the plain build only (test review 2026-11-24, local/test-review-2026-11-24.md 5.4-5.5): the source checks and script self-tests (cmake -P, python -I
# over the source tree, no binary of this build), and the windowed and GPU runs of `kamata` whose checks are of the process (host_live_smoke, host_fast_boot_determinism,
# host_gp_round_loads; the native code they reach is sanitised and second-compiled by smaller tests).
if(NOT KAMATA_SANITIZE AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  set(KAMATA_PLAIN_BUILD ON)
else()
  set(KAMATA_PLAIN_BUILD OFF)
endif()

# The C and C++ runtime linked in statically (/MT, /MTd), so that kamata.exe runs alone on a PC without the Visual C++ redistributable (the portable launch, owner 2026-11-21:
# docs/status/k8/portable-launch.md). Set before any target, so the fetched dependencies (SDL3, libchdr, Tracy) build with it too. The ASan preset keeps the DLL runtime (/MD), the one MSVC's
# AddressSanitizer is documented and tested with here.
if(KAMATA_SANITIZE)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
else()
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# A release holds nothing of the machine it was built on and the same source gives the same file (K10 P1): no build time stamps (/Brepro), no path of the build folder in the debug
# directory (/PDBALTPATH) and none in __FILE__ (the source folder is trimmed from it). Release configs only. docs/status/k10/package.md says what was measured.
if(MSVC)
  file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}" _kamata_native_source_dir)
  if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")   # clang-cl
    add_compile_options("$<$<CONFIG:Release>:/clang:-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.>")
  else()
    add_compile_options("$<$<CONFIG:Release>:/Brepro>" "$<$<CONFIG:Release>:/d1trimfile:${_kamata_native_source_dir}>")
  endif()
  add_compile_options("$<$<CONFIG:Release>:/Z7>")   # debug information in the objects: kamata.exe links it into a kept PDB (src/host/CMakeLists.txt); the other targets do not ask for one
  add_link_options("$<$<CONFIG:Release>:/Brepro>" "$<$<CONFIG:Release>:/PDBALTPATH:%_PDB%>")
endif()

include(KamataProfile)

enable_testing()

add_subdirectory(src/core)
add_subdirectory(src/career)
add_subdirectory(src/view)
add_subdirectory(src/ui)
add_subdirectory(src/sim)
add_subdirectory(src/assets)
add_subdirectory(src/load)
add_subdirectory(src/audio)
add_subdirectory(src/flow)
add_subdirectory(third_party/fsr2)
add_subdirectory(src/rhi)
add_subdirectory(src/render/frontend)
add_subdirectory(src/render/hud)
add_subdirectory(src/render/menu)
add_subdirectory(src/render/hud_pass)
add_subdirectory(src/render/menu_trail)
add_subdirectory(src/render/picture_resolve)
add_subdirectory(src/render/logo_pass)
add_subdirectory(src/render/screen_pass)
add_subdirectory(src/render/targets)
add_subdirectory(src/render/raytrace)
add_subdirectory(src/render/execute)
add_subdirectory(src/render/post)
add_subdirectory(src/render/present)
add_subdirectory(src/render/frame)
add_subdirectory(tools/census)
add_subdirectory(tools/trail)
add_subdirectory(tools/oracle_import)
add_subdirectory(tools/frame_submit)
add_subdirectory(tools/kamatatool)
add_subdirectory(src/host)
if(KAMATA_BUILD_HOST)
  add_subdirectory(tools/ffb_probe)   # the wheel and haptics probe (RRV-arcade/FFB-PROBE.md): needs the host's SDL3
endif()
add_subdirectory(tests)

# Layering: no Windows or graphics-API header outside src/host and src/rhi,
# no x86 intrinsics in src/core or src/sim (plan, section 8, Later ports).
add_custom_target(check_layering
  COMMAND ${CMAKE_COMMAND} -DKAMATA_SOURCE_DIR=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/CheckLayering.cmake
  COMMENT "Checking source layering"
  VERBATIM)
if(KAMATA_PLAIN_BUILD)   # a check of the source tree: the same answer in every preset
  add_test(NAME layering
    COMMAND ${CMAKE_COMMAND} -DKAMATA_SOURCE_DIR=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/CheckLayering.cmake)
endif()

# The compiler rules are checked at the end of configuration, after every
# target has its final flags.
cmake_language(DEFER DIRECTORY ${CMAKE_SOURCE_DIR} CALL kamata_verify_sim_rules)
