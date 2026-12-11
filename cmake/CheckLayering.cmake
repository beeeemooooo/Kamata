# Run with: cmake -DKAMATA_SOURCE_DIR=<repo> -P CheckLayering.cmake
# Fails when a source file breaks the layering rules of plan section 8.
#
# A `-P` script inherits no policies from the project: without this line `IN_LIST` is the OLD spelling and the check
# stops at its first use. 3.25 is the project's own minimum (CMakeLists.txt).
cmake_minimum_required(VERSION 3.25)

if(NOT KAMATA_SOURCE_DIR)
  message(FATAL_ERROR "KAMATA_SOURCE_DIR not set")
endif()

# Only these directories may see the OS, SDL or a graphics API.
set(_sdl_re "#[ \t]*include[ \t]*[<\"](SDL3/[A-Za-z_]+\\.h)[>\"]")
# Matched against the lower-cased text (Windows.h and windows.h are one file on the platform this ships on), so the names here are lower case. Apple's frameworks (Metal, AppKit, ...)
# in a nested folder or as C++ headers (metal-cpp's Metal/Metal.hpp) and the POSIX / Darwin system headers count too (K13).
set(_platform_re "#[ \t]*include[ \t]*[<\"](((windows[a-z]*|winsock2|d3d1[0-9][a-z_]*|d3dcommon|dxgi[0-9a-z_]*|d3dcompiler|dxcapi|dwmapi|dcomp|wrl|wrl/[a-z_]+|pix3?|vulkan/[a-z_.]+|sdl3/[a-z_]+|sdl|unistd|fcntl|pthread|dlfcn|(metal|metalfx|metalkit|quartzcore|appkit|cocoa|foundation|corefoundation|coregraphics|corevideo|iokit|gamecontroller|avfoundation|audiotoolbox|coreaudio|objc|mach|dispatch|sys)/[a-z_/]+)\\.h(pp)?)|(tracy/tracy(d3d1[0-9]|vulkan|opengl|opencl)\\.hpp))[>\"]")
# An include that climbs out of the including file's directory ties it to the tree's layout: every include is spelled from src/ (or tests/).
set(_relative_up_re "#[ \t]*include[ \t]*\"\\.\\./")
# No x86 intrinsics in the simulation or its core.
set(_intrin_re "#[ \t]*include[ \t]*[<\"]((x|e|p|t|s|n|w|a)?mmintrin|immintrin|intrin|intrin0|arm_neon)\\.h[>\"]")

# src/core and src/sim may not include the layers above them, nor the view layer beside them: the adapter in src/host is the one place that sees
# both (K3 plan 3.1).
set(_upward_re "#[ \t]*include[ \t]*[<\"]((rhi|host|render|audio|ui|flow|assets|load|view|career)/[A-Za-z0-9_./]+)[>\"]")
# src/core is the bottom layer, below src/sim too. src/rhi may use only src/core.
set(_core_upward_re "#[ \t]*include[ \t]*[<\"]((sim)/[A-Za-z0-9_./]+)[>\"]")
set(_rhi_upward_re "#[ \t]*include[ \t]*[<\"]((sim|host|render|audio|ui|flow|assets|load|view|career)/[A-Za-z0-9_./]+)[>\"]")

# No host maths library in the simulation, its core or the view (plan 6.1; K3 plan 3.4: V7 compares two compilers): the sine, cosine, arc,
# exponential and power functions differ between them. The game's own are in src/core (trig.h, atan.h); the square root and the absolute value are exact.
set(_libm_re "(std::|::|[^A-Za-z0-9_.:>])(sin|cos|tan|asin|acos|atan|atan2|sinh|cosh|tanh|exp|exp2|log|log2|log10|pow|cbrt|hypot|fma|fmod)f?[ \t]*\\(")

# The code that ships does not see the test layer: the field maps and the loaders of tests/v1, the oracle's importer, the V0 execution layer.
set(_test_layer_re "#[ \t]*include[ \t]*[<\"]((thunks|oracle_import|v0|v1|ee)/[A-Za-z0-9_./]+|tree_machine\\.h|sim_image\\.h|sim_data_load\\.h|state_compare\\.h|state_walk\\.h|field_map\\.h|check\\.h|ps2_[a-z_]+\\.h)[>\"]")

# src/assets sits on core alone: nothing above it, and not the simulation beside it.
set(_assets_upward_re "#[ \t]*include[ \t]*[<\"]((sim|rhi|host|render|audio|ui|flow|load|view|career)/[A-Za-z0-9_./]+)[>\"]")
# src/load sits on core, sim and assets: it is the one layer that sees the simulation's data records and the assets' parsed files together, and
# it reads no file itself. Nothing above it (the platform layers) may be included by it.
set(_load_upward_re "#[ \t]*include[ \t]*[<\"]((rhi|host|render|audio|ui|flow|view|career)/[A-Za-z0-9_./]+)[>\"]")
set(_load_include_re "#[ \t]*include[ \t]*[<\"](load/[A-Za-z0-9_./]+)[>\"]")
# src/view sits on core alone: the plain-data contract between the simulation and the picture. It sees neither side of it.
# Any include of another directory's header other than core/ and view/ is refused (an allow-list, so a layer added later is refused too).
set(_view_include_any_re "#[ \t]*include[ \t]*[<\"][A-Za-z0-9_]+/[A-Za-z0-9_./]+[>\"]")
# src/flow (the game's mode machine, ours: docs/ARCHITECTURE.md D489) sits on core alone for now; the host includes it and nothing else but tests does: the screens (ui)
# and the renderer do not see which mode runs.
set(_flow_include_re "#[ \t]*include[ \t]*[<\"](flow/[A-Za-z0-9_./]+)[>\"]")
# Nothing below the host includes it: the renderer, audio and the ui do not reach the simulation's records through the adapter.
set(_above_host_re "#[ \t]*include[ \t]*[<\"](host/[A-Za-z0-9_./]+)[>\"]")
# src/render draws what the view says and reads no simulation record (and no loader: the check on the loader's includers).
set(_frontend_rhi_re "#[ \t]*include[ \t]*[<\"](rhi/[A-Za-z0-9_./]+)[>\"]")
set(_render_sim_re "#[ \t]*include[ \t]*[<\"](sim/[A-Za-z0-9_./]+)[>\"]")
set(_sim_include_re "#[ \t]*include[ \t]*[<\"](sim/[A-Za-z0-9_./]+)[>\"]")
set(_view_include_re "#[ \t]*include[ \t]*[<\"](view/[A-Za-z0-9_./]+)[>\"]")
# src/audio (K4 M1: Kamata's mixer, docs/ARCHITECTURE.md D630) sits on core and assets. Allow-listed, so a layer added later is refused too. Nothing else in src includes it but
# the host, which owns the mixer (K4_PLAN decisions 5 and 10); inside the host the files that may include both the simulation and the mixer are the adapter and its stream half (`host/sound_adapter.*`, `host/sound_streams.*`).
set(_audio_include_re "#[ \t]*include[ \t]*[<\"](audio/[A-Za-z0-9_./]+)[>\"]")
# FSR 2's own headers.
set(_ffx_re "#[ \t]*include[ \t]*[<\"](ffx_[A-Za-z0-9_./]*|dx12/[A-Za-z0-9_./]*)[>\"]")
# libchdr is the CHD reader's own dependency: no other file reads a disc image.
set(_chdr_re "#[ \t]*include[ \t]*[<\"](libchdr/[A-Za-z0-9_./]+)[>\"]")
# bc7enc is the texture codec's own dependency: no other file encodes or decodes a block.
set(_bc7enc_re "#[ \t]*include[ \t]*[<\"](bc7enc\\.h|bc7decomp\\.h)[>\"]")

# Outside src/rhi, only these RHI headers may be included: the interface, the layout description and the error type. Everything else under rhi/ is internal.
set(_rhi_public "rhi/gpu.h" "rhi/layout.h" "rhi/error.h" "rhi/present/swapchain.h")
# The hooks of the RHI's tests (the `kamata_rhi_test_hooks` library, which the shipped program does not link): only tests/ and tools/ include them.
set(_rhi_test_only "rhi/test_hooks.h" "rhi/metal/metal_test_hooks.h")   # (the Metal backend's, from slice 7: a tool reads a frame's GPU time through it)

file(GLOB_RECURSE _files RELATIVE ${KAMATA_SOURCE_DIR}
  ${KAMATA_SOURCE_DIR}/src/*.h ${KAMATA_SOURCE_DIR}/src/*.hpp ${KAMATA_SOURCE_DIR}/src/*.cpp
  ${KAMATA_SOURCE_DIR}/src/*.c ${KAMATA_SOURCE_DIR}/src/*.inl ${KAMATA_SOURCE_DIR}/src/*.mm ${KAMATA_SOURCE_DIR}/src/*.m
  ${KAMATA_SOURCE_DIR}/tests/*.h ${KAMATA_SOURCE_DIR}/tests/*.cpp ${KAMATA_SOURCE_DIR}/tests/*.mm
  ${KAMATA_SOURCE_DIR}/tools/*.h ${KAMATA_SOURCE_DIR}/tools/*.cpp ${KAMATA_SOURCE_DIR}/tools/*.mm)

# Research scripts and their helpers are not built into the program.
list(FILTER _files EXCLUDE REGEX "^tools/study/")

set(_bad "")
foreach(f IN LISTS _files)
  file(READ ${KAMATA_SOURCE_DIR}/${f} _text)
  # Objective-C (.mm, .m) spells an include `#import <X/Y.h>` and a framework `@import X;`: both are read as the #include they stand for, so every rule below sees them.
  string(REGEX REPLACE "#([ \t]*)import" "#\\1include" _text "${_text}")
  string(REGEX REPLACE "@import[ \t]+([A-Za-z0-9_]+)" "#include <\\1/\\1.h>" _text "${_text}")
  string(TOLOWER "${_text}" _text_lc)
  if(_text MATCHES "${_relative_up_re}")
    list(APPEND _bad "${f}: includes a header by a relative `../` path; spell it from src/ (or tests/)")
  endif()
  # A member named after its offset (`unknown1F4`) exists only in a generated record: hand-written code names what it uses (simstate.md 7.10).
  if(f MATCHES "^src/" AND NOT _text MATCHES "GENERATED by tools/simgen" AND _text MATCHES "[^A-Za-z0-9_]unknown[0-9A-F]+[^A-Za-z0-9_]")
    list(APPEND _bad "${f}: names a member `unknown<offset>`, which only a generated record has: name the field in the table (docs/behaviour/*-fields.tsv)")
  endif()
  # The wheel probe (tools/ffb_probe, RRV-arcade/FFB-PROBE.md) is the one tool that speaks SDL itself: it exists to ask
  # SDL what a wheel exposes and to run a haptic effect, which no interface in src/ can answer without a window. Every
  # other tool and test goes through the interfaces in src/.
  if(NOT f MATCHES "^src/(host|rhi)/" AND NOT f STREQUAL "tools/ffb_probe/ffb_probe.cpp")
    if(_text_lc MATCHES "${_platform_re}")
      list(APPEND _bad "${f}: platform or graphics-API header outside src/host and src/rhi (${CMAKE_MATCH_1}); tests and tools go through the interfaces in src/")
    endif()
  endif()
  if(NOT f MATCHES "^src/rhi/")
    string(REGEX MATCHALL "#[ \t]*include[ \t]*[<\"]rhi/[A-Za-z0-9_./]+[>\"]" _rhi_incs "${_text}")
    foreach(inc IN LISTS _rhi_incs)
      string(REGEX REPLACE ".*[<\"](rhi/[A-Za-z0-9_./]+)[>\"].*" "\\1" _hdr "${inc}")
      if(_hdr IN_LIST _rhi_test_only)
        if(NOT f MATCHES "^(tests|tools)/")
          list(APPEND _bad "${f}: includes ${_hdr}, a hook of the RHI's tests; only tests/ and tools/ include it")
        endif()
      elseif(NOT _hdr IN_LIST _rhi_public)
        list(APPEND _bad "${f}: includes ${_hdr}, which is not part of the RHI's public surface")
      endif()
    endforeach()
  endif()
  # The capability smoke test (src/rhi/caps_smoke) is the RHI's conformance test: it sees the interface (rhi/gpu.h, layout.h, error.h),
  # core and its own files, and no API header, even though it lives under src/rhi.
  if(f MATCHES "^src/rhi/caps_smoke/")
    if(_text_lc MATCHES "${_platform_re}")
      list(APPEND _bad "${f}: the capability smoke test includes an API or platform header (${CMAKE_MATCH_1}); it uses rhi/gpu.h only")
    endif()
    string(REGEX MATCHALL "${_view_include_any_re}" _smoke_incs "${_text}")
    foreach(inc IN LISTS _smoke_incs)
      string(REGEX REPLACE ".*[<\"]([A-Za-z0-9_./]+)[>\"].*" "\\1" _hdr "${inc}")
      if(NOT _hdr MATCHES "^(core/|rhi/caps_smoke/)" AND NOT _hdr IN_LIST _rhi_public)
        list(APPEND _bad "${f}: the capability smoke test includes ${_hdr}; it may include rhi/gpu.h, rhi/layout.h, rhi/error.h, core/ and its own headers")
      endif()
    endforeach()
  endif()
  if(f MATCHES "^src/load/" AND _text MATCHES "${_intrin_re}")
    list(APPEND _bad "${f}: intrinsics header in the loader (${CMAKE_MATCH_1})")
  endif()
  if(f MATCHES "^src/(core|sim)/")
    if(_text MATCHES "${_intrin_re}")
      list(APPEND _bad "${f}: intrinsics header in the simulation or core (${CMAKE_MATCH_1})")
    endif()
    # Every target exports all of src/, so only this check keeps the
    # simulation from reaching the layers above it.
    if(_text MATCHES "${_upward_re}")
      list(APPEND _bad "${f}: simulation or core includes a higher layer (${CMAKE_MATCH_1})")
    endif()
  endif()
  if(f MATCHES "^src/" AND _text MATCHES "${_test_layer_re}")
    list(APPEND _bad "${f}: the code that ships includes the test layer (${CMAKE_MATCH_1})")
  endif()
  if(f MATCHES "^src/core/" AND _text MATCHES "${_core_upward_re}")
    list(APPEND _bad "${f}: core includes the simulation (${CMAKE_MATCH_1})")
  endif()
  if(f MATCHES "^src/assets/" AND _text MATCHES "${_assets_upward_re}")
    list(APPEND _bad "${f}: the assets layer may use only core, not ${CMAKE_MATCH_1}")
  endif()
  # FSR 2's headers (ffx_*.h and its dx12/ backend) are the vendor half's: only src/rhi/d3d12/fsr includes them.
  if(NOT f MATCHES "^src/rhi/d3d12/fsr/" AND _text MATCHES "${_ffx_re}")
    list(APPEND _bad "${f}: includes ${CMAKE_MATCH_1}, a header of FSR 2; only src/rhi/d3d12/fsr sees it")
  endif()
  if(NOT f MATCHES "^src/assets/chd_sector_reader\\.cpp$" AND _text MATCHES "${_chdr_re}")
    list(APPEND _bad "${f}: includes ${CMAKE_MATCH_1}; only src/assets/chd_sector_reader.cpp reads a disc image")
  endif()
  if(NOT f MATCHES "^src/render/texture_codec/texture_codec\\.cpp$" AND _text MATCHES "${_bc7enc_re}")
    list(APPEND _bad "${f}: includes ${CMAKE_MATCH_1}; only src/render/texture_codec/texture_codec.cpp uses the BC7 encoder")
  endif()
  if(f MATCHES "^src/(render|audio|ui)/" AND _text MATCHES "${_flow_include_re}")
    list(APPEND _bad "${f}: only the host includes the mode machine, not ${CMAKE_MATCH_1}")
  endif()
  if(f MATCHES "^src/(render|audio|ui)/" AND _text MATCHES "${_load_include_re}")
    list(APPEND _bad "${f}: only the host (and tests and tools) include the loader, not ${CMAKE_MATCH_1}")
  endif()
  if(f MATCHES "^src/load/" AND _text MATCHES "${_load_upward_re}")
    list(APPEND _bad "${f}: the loader may use only core, sim and assets, not ${CMAKE_MATCH_1}")
  endif()
  # The comments name the game's own functions (atanf, sinf, the addresses): only code is looked at.
  string(REGEX REPLACE "//[^\n]*" "" _code "${_text}")
  if(f MATCHES "^src/(core|sim|view|ui|career|flow|audio|render/frontend|render/hud|render/menu|render/hud_pass/scale|render/post/plan|render/present/plan|render/logo_pass/plan)/|^src/host/view_adapter\\.(h|cpp)$" AND _code MATCHES "${_libm_re}")
    list(APPEND _bad "${f}: host maths function (${CMAKE_MATCH_0}) in the simulation, core, view, ui, career,the renderer's frontend, the HUD's layout or a plan directory, or the host view adapter: use the game's own (core/trig.h, core/atan.h)")
  endif()
  if(f MATCHES "^src/(view|ui|career|flow|audio)/" AND _text MATCHES "${_intrin_re}")
    list(APPEND _bad "${f}: intrinsics header in the view, ui, career, flow or audio layer (${CMAKE_MATCH_1})")
  endif()
  if(f MATCHES "^src/audio/")
    string(REGEX MATCHALL "${_view_include_any_re}" _audio_incs "${_text}")
    foreach(inc IN LISTS _audio_incs)
      string(REGEX REPLACE "#[ \t]*include[ \t]*[<\"]([A-Za-z0-9_]+)/.*" "\\1" _dir "${inc}")
      if(NOT _dir STREQUAL "core" AND NOT _dir STREQUAL "assets" AND NOT _dir STREQUAL "audio")
        list(APPEND _bad "${f}: the audio layer may use only core and assets, not ${inc}")
      endif()
    endforeach()
  endif()
  if(f MATCHES "^src/" AND NOT f MATCHES "^src/(audio|host)/" AND _text MATCHES "${_audio_include_re}")
    list(APPEND _bad "${f}: only the host (which owns the mixer) includes the audio layer (${CMAKE_MATCH_1})")
  endif()
  # The host's audio parts (the engine, the ring, the assets) know commands and samples, never the simulation: `sound_adapter`, `sound_wants` and `race_sound` are the ones that do.
  if(f MATCHES "^src/host/(audio_engine|audio_ring|sound_assets)\\.(h|cpp)$" AND _text MATCHES "${_sim_include_re}")
    list(APPEND _bad "${f}: the host's audio parts include no simulation header (${CMAKE_MATCH_1})")
  endif()
  # The other side: the one reader of the sound tables for the assets (`sound_wants`) sees the simulation and plain data, never the mixer; `sound_assets` (above) the mixer and plain data, never the simulation.
  if(f MATCHES "^src/host/sound_wants\\.(h|cpp)$" AND _text MATCHES "${_audio_include_re}")
    list(APPEND _bad "${f}: host/sound_wants includes no audio header (${CMAKE_MATCH_1})")
  endif()
  if(f MATCHES "^src/" AND NOT f MATCHES "^src/host/sound_(adapter|streams)\\.(h|cpp)$" AND _text MATCHES "${_sim_include_re}" AND _text MATCHES "${_audio_include_re}")
    list(APPEND _bad "${f}: includes both the simulation and the audio layer; only src/host/sound_adapter and sound_streams do")
  endif()
  # The mode machine sits on core alone while it holds no screen of its own (the ui layer comes later; widening this is a register row).
  if(f MATCHES "^src/flow/")
    string(REGEX MATCHALL "${_view_include_any_re}" _flow_incs "${_text}")
    foreach(inc IN LISTS _flow_incs)
      string(REGEX REPLACE "#[ \t]*include[ \t]*[<\"]([A-Za-z0-9_]+)/.*" "\\1" _dir "${inc}")
      if(NOT _dir STREQUAL "core" AND NOT _dir STREQUAL "flow")
        list(APPEND _bad "${f}: the flow layer may use only core, not ${inc}")
      endif()
    endforeach()
  endif()
  if(f MATCHES "^src/view/")
    string(REGEX MATCHALL "${_view_include_any_re}" _view_incs "${_text}")
    foreach(inc IN LISTS _view_incs)
      string(REGEX REPLACE "#[ \t]*include[ \t]*[<\"]([A-Za-z0-9_]+)/.*" "\\1" _dir "${inc}")
      if(NOT _dir STREQUAL "core" AND NOT _dir STREQUAL "view")
        list(APPEND _bad "${f}: the view layer may use only core, not ${inc}")
      endif()
    endforeach()
  endif()
  # src/ui holds the screen producers (the logo's screen first, D484): pure functions of the screen's own state and the data its caller hands it, to the view's plain data. It sees only core and
  # the view contract (an allow-list, like the view's); the assets and the loader are the host's to read, and the renderer is the next layer along, never an input.
  if(f MATCHES "^src/ui/")
    string(REGEX MATCHALL "${_view_include_any_re}" _ui_incs "${_text}")
    foreach(inc IN LISTS _ui_incs)
      string(REGEX REPLACE "#[ 	]*include[ 	]*[<\"]([A-Za-z0-9_]+)/.*" "\\1" _dir "${inc}")
      # The career record is for the menus' screens (docs/K8_PLAN.md 3.1): src/ui/menu only, not the logo, title, loading or cinematic.
      if(_dir STREQUAL "career" AND NOT f MATCHES "^src/ui/menu/")
        list(APPEND _bad "${f}: only src/ui/menu includes the career record, not the rest of the ui layer (${inc})")
      elseif(NOT _dir STREQUAL "core" AND NOT _dir STREQUAL "view" AND NOT _dir STREQUAL "ui" AND NOT _dir STREQUAL "career")
        list(APPEND _bad "${f}: the ui layer may use only core, the view and the career record, not ${inc}")
      endif()
    endforeach()
  endif()
  # The game's menus keep no state outside `MenuState` (K8, docs/K8_PLAN.md 3.3): no mutable static variable, no thread_local, in the kit, the machine or any screen.
  if(f MATCHES "^src/ui/menu/(kit|machine|screens)/")
    string(REGEX MATCHALL "(^|\n)[ 	]*(static|thread_local)[ 	][^\n]*" _static_lines "${_text}")
    foreach(line IN LISTS _static_lines)
      # A variable, not a function: after the type and the name comes `=`, `;`, `{` or `[`, not `(` (so `static int x = f();` is a variable and `static int f(int a)` is not).
      if(NOT line MATCHES "(static|thread_local)[ 	]+(const|constexpr|inline[ 	]+constexpr)[ 	]" AND line MATCHES "(static|thread_local)[ 	]+[^(=;{]*[ 	*&]+[A-Za-z_][A-Za-z0-9_]*[ 	]*(=|;|\\{|\\[)")
        list(APPEND _bad "${f}: a mutable static variable in the menus (state belongs in MenuState): ${line}")
      endif()
    endforeach()
  endif()
  # The menus' test module (K8, docs/K8_PLAN.md 3.6) links only the menus' libraries: core, the view and the ui (its own helpers are included as menu/...). No simulation, loader, assets, renderer, flow or host, so a screen runs in a second with no disc and no GPU.
  if(f MATCHES "^tests/menu/")
    string(REGEX MATCHALL "${_view_include_any_re}" _menu_test_incs "${_text}")
    foreach(inc IN LISTS _menu_test_incs)
      string(REGEX REPLACE "#[ 	]*include[ 	]*[<\"]([A-Za-z0-9_]+)/.*" "\\1" _dir "${inc}")
      if(NOT _dir STREQUAL "core" AND NOT _dir STREQUAL "view" AND NOT _dir STREQUAL "ui" AND NOT _dir STREQUAL "menu" AND NOT _dir STREQUAL "career")
        list(APPEND _bad "${f}: the menus' test module may use only core, view, ui and career, not ${inc}")
      endif()
    endforeach()
  endif()
  # src/career (K8 C1a, docs/K8_PLAN.md 3.1) is the player's record and the save's codec: pure data and functions over core alone. The screens (ui), the host and tests include it;
  # the simulation, the view, the renderer, the flow, the loader, the assets and the mixer never do (a race's end reaches the career as a fact the host hands over).
  if(f MATCHES "^src/career/")
    string(REGEX MATCHALL "${_view_include_any_re}" _career_incs "${_text}")
    foreach(inc IN LISTS _career_incs)
      string(REGEX REPLACE "#[ 	]*include[ 	]*[<\"]([A-Za-z0-9_]+)/.*" "\\1" _dir "${inc}")
      if(NOT _dir STREQUAL "core" AND NOT _dir STREQUAL "career")
        list(APPEND _bad "${f}: the career layer may use only core, not ${inc}")
      endif()
    endforeach()
  endif()
  # (core, sim, assets, load and rhi are refused by their own rows above; view, flow and audio by their allow-lists.)
  if(f MATCHES "^src/render/" AND _text MATCHES "#[ \t]*include[ \t]*[<\"](career/[A-Za-z0-9_./]+)[>\"]")
    list(APPEND _bad "${f}: only the screens (ui), the host and tests include the career record, not the renderer (${CMAKE_MATCH_1})")
  endif()
  # The host's own libraries (the adapter, the frame log's sink, the race's composition) link no SDL, no device and no platform header, so that tests link them and `--headless`
  # runs with no window: only the entry point `main.cpp` and the windowed run's subdirectory `src/host/live/` (the window, K3 G slice 2) are platform code.
  # One file is the exception for the platform header alone (K10 S1, D1244): file_bytes.cpp, the one home of the atomic write, calls MoveFileExW (write-through) and FlushFileBuffers, which the C library has no spelling for.
  # And one more (K13 phase 1): lock_file.cpp, the one home of the lock between starts (CreateFileW with no delete sharing; flock, fstat), which the C++ library has no spelling for.
  if(f MATCHES "^src/host/" AND NOT f STREQUAL "src/host/main.cpp" AND NOT f MATCHES "^src/host/live/")
    if(_text_lc MATCHES "${_platform_re}" AND NOT f STREQUAL "src/host/file_bytes.cpp" AND NOT f STREQUAL "src/host/lock_file.cpp")
      list(APPEND _bad "${f}: the host's libraries link no SDL and see no platform header (${CMAKE_MATCH_1}); only main.cpp and src/host/live/ do")
    endif()
    if(_text MATCHES "${_frontend_rhi_re}")
      list(APPEND _bad "${f}: the host's libraries make no device (${CMAKE_MATCH_1}); only main.cpp and src/host/live/ include the RHI")
    endif()
  endif()
  set(_sdl_files_re "window|sound_device|user_data|launch_dialogs_mac|console_mac")   # the one list of the files that may call SDL
  set(_sdl_files_text "src/host/live/window.cpp, sound_device.cpp, user_data.cpp and the Mac's launch_dialogs_mac.cpp and console_mac.cpp (SDL3's dialogs)")
  # SDL is called from three files: the window, the audio device (K4 H) and the user's data folder (K5 B); the Mac adds the two that show its dialogs through SDL3 (K13 phase 3). The rest of the windowed run sees the window through live/window.h, the device through live/sound_device.h, the folder through live/user_data.h and the RHI through its interface.
  if(f MATCHES "^src/host/live/" AND NOT f MATCHES "^src/host/live/(${_sdl_files_re})\\.cpp$" AND _text MATCHES "${_sdl_re}")
    list(APPEND _bad "${f}: SDL is called from ${_sdl_files_text} only (${CMAKE_MATCH_1})")
  endif()
  # The profiler's zones (core/profile.h, Tracy in the profile build) are for the host and the renderer; the simulation, the view contract, the renderer's frontend, the HUD's layout and the plan directories, which build under
  # the simulation's float rules and are hashed, never include them.
  if(f MATCHES "^src/(sim|view|ui|career|audio|render/frontend|render/hud|render/post/plan|render/present/plan)/" AND _text MATCHES "#[ \t]*include[ \t]*[<\"]core/profile\\.h[>\"]")
    list(APPEND _bad "${f}: the simulation, the view, the career record and the renderer's frontend do not include core/profile.h (the profiler's zones), nor do the HUD's layout and the plans")
  endif()
  if(f MATCHES "^src/(render|audio|ui|flow)/" AND _text MATCHES "${_above_host_re}")
    list(APPEND _bad "${f}: nothing below the host includes it (${CMAKE_MATCH_1})")
  endif()
  # The renderer's frontend and the HUD's layout are pure functions of the view's facts to plain data: it sees no graphics API wrapper (the executor beside it does).
  if(f MATCHES "^src/render/(frontend|hud|hud_pass/scale|post/plan|present/plan|screen_pass/detail|logo_pass/plan)/|^src/render/picture_view\.h$" AND _text MATCHES "${_frontend_rhi_re}")
    list(APPEND _bad "${f}: the renderer's frontend, the HUD's layout and the plans (post/plan, present/plan) do not include the RHI (${CMAKE_MATCH_1}); the executor and the passes do")
  endif()
  # The HUD's layout sits on the frontend (it makes `Layer2d`); the frontend does not know it.
  if(f MATCHES "^src/render/frontend/" AND _text MATCHES "#[ 	]*include[ 	]*[<\"](render/hud/[A-Za-z0-9_./]+)[>\"]")
    list(APPEND _bad "${f}: the renderer's frontend is below the HUD's layout and does not include it (${CMAKE_MATCH_1})")
  endif()
  # The renderer reads the logo's hand-over from the view and never the screen producers: `ui` sits beside `render` on the view (D484).
  if(f MATCHES "^src/render/" AND _text MATCHES "#[ 	]*include[ 	]*[<\"](ui/[A-Za-z0-9_./]+)[>\"]")
    list(APPEND _bad "${f}: the renderer reads the view, not the screen producers (${CMAKE_MATCH_1})")
  endif()
  if(f MATCHES "^src/render/" AND _text MATCHES "${_render_sim_re}")
    list(APPEND _bad "${f}: the renderer reads the view, not the simulation (${CMAKE_MATCH_1})")
  endif()
  # Inside src, only the adapter that fills the view contract (the race view) includes both the simulation and the view.
  if(f MATCHES "^src/" AND NOT f MATCHES "^src/host/view_adapter\\.(h|cpp)$" AND _text MATCHES "${_sim_include_re}" AND _text MATCHES "${_view_include_re}")
    list(APPEND _bad "${f}: includes both the simulation and the view; only the adapter src/host/view_adapter (.h and .cpp) does")
  endif()
  if(f MATCHES "^src/rhi/" AND _text MATCHES "${_rhi_upward_re}")
    list(APPEND _bad "${f}: the RHI may use only core, not ${CMAKE_MATCH_1}")
  endif()
endforeach()

list(LENGTH _files _n)
if(_bad)
  string(REPLACE ";" "\n  " _msg "${_bad}")
  message(FATAL_ERROR "Layering violations:\n  ${_msg}")
endif()
message(STATUS "Layering OK (${_n} source files)")
