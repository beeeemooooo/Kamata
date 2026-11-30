# Compiler rules for the simulation, bots, test drivers and tools
# (plan, section 6.1): no fast-math, FMA contraction off, expressions keep the
# game's order. Every such target calls kamata_sim_target().

# Flags that must never reach a simulation target.
set(_KAMATA_FORBIDDEN_FLAGS
  "/fp:fast" "/fp:contract" "-ffast-math" "-Ofast" "-ffp-contract=fast" "-ffp-contract=on"
  "-funsafe-math-optimizations" "-fassociative-math" "-freciprocal-math" "-ffinite-math-only"
  "/clang:-ffast-math" "/clang:-ffp-contract=fast" "/clang:-ffp-contract=on" "/arch:AVX512")

function(kamata_sim_target target)
  if(MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")   # clang-cl
    target_compile_options(${target} PRIVATE
      /fp:precise
      /clang:-ffp-contract=off /clang:-fno-fast-math /clang:-fno-unsafe-math-optimizations)
  elseif(MSVC)
    # /fp:precise is the default; stated so the rule is visible. MSVC contracts
    # only under /fp:contract, which is forbidden above.
    target_compile_options(${target} PRIVATE /fp:precise)
  else()
    target_compile_options(${target} PRIVATE
      -ffp-contract=off -fno-fast-math -fno-unsafe-math-optimizations -fexcess-precision=standard)
  endif()
  set_property(GLOBAL APPEND PROPERTY KAMATA_SIM_TARGET_LIST ${target})
endfunction()

function(kamata_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endfunction()

function(kamata_sanitize target)
  if(KAMATA_SANITIZE)
    # MSVC's x64 AddressSanitizer. The Build Tools' clang-cl ships only i386
    # sanitiser runtimes and no x64 UBSan, so undefined-behaviour checking is
    # not available on this PC (plan, 7.1 asks for it).
    if(MSVC AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
      target_compile_options(${target} PRIVATE /fsanitize=address)
    else()
      message(FATAL_ERROR "KAMATA_SANITIZE is MSVC AddressSanitizer only on this PC")
    endif()
  endif()
endfunction()

# kamata_large_stack(<executable>): a 16 MB main-thread stack, the one place the size is set. For the programs that hold frames, facts or scenes on the stack, which the default 1 MB does not fit once a
# build's frames grow (a sanitised build, or one without optimisation): `kamata` and `kamata-console` (the race loop's frames, some 190 KB each), `kamatatool` (`frame-hash`, 2026-11-21) and the tests that keep
# several such values on the stack (`kamata_host_race_tests`, `kamata_render_frontend_tests`; msvc-asan, 2026-11-09).
function(kamata_large_stack target)
  if(MSVC)
    target_link_options(${target} PRIVATE /STACK:16777216)
  endif()
endfunction()

# kamata_delay_load_nonknown(<executable>): the one list of the imports that are loaded at their first use, after `main` has restricted the DLL search to the system folder (K10 review N3, host/live/dll_search.h), not by
# the loader before `main` from the folder of the executable. Not in it: the Windows "known DLLs" (kernel32, user32, gdi32, advapi32, shell32, ole32, oleaut32, imm32, setupapi), which no DLL beside the program can
# replace. Used by `kamata`, `kamata-console` and the crash dump's check, which must reach DbgHelp the way the shipped program does. The programs also hold the failure hook (host/live/delay_load_hook.cpp).
function(kamata_delay_load_nonknown target)
  if(MSVC)
    target_link_libraries(${target} PRIVATE delayimp)
    foreach(_dll dbghelp version winhttp dwmapi winmm d3d12 dxgi bcrypt wintrust crypt32 comctl32)
      target_link_options(${target} PRIVATE "/DELAYLOAD:${_dll}.dll")
    endforeach()
  endif()
endfunction()

# kamata_add_test(<ctest name> <target> SOURCES files... [LIBS libs...] [INCLUDES dirs...])
# One disc-free test executable under the simulation's rules, with the project's warnings and sanitiser, run as
# `<target>` with no arguments. A test that needs more (an extra option, a command line over files) adds it to the
# target afterwards. tests/check.h is on the include path.
function(kamata_add_test name target)
  cmake_parse_arguments(T "" "" "SOURCES;LIBS;INCLUDES" ${ARGN})
  if(NOT T_SOURCES)
    message(FATAL_ERROR "kamata_add_test(${name}): SOURCES is required")
  endif()
  add_executable(${target} ${T_SOURCES})
  if(T_LIBS)
    target_link_libraries(${target} PRIVATE ${T_LIBS})
  endif()
  target_include_directories(${target} PRIVATE ${CMAKE_SOURCE_DIR}/tests ${T_INCLUDES})
  kamata_sim_target(${target})
  kamata_warnings(${target})
  kamata_sanitize(${target})
  add_test(NAME ${name} COMMAND ${target})
endfunction()

# Runs deferred, after every target is defined: fails configuration when any
# simulation target, or the global flags, carry a forbidden flag.
function(kamata_verify_sim_rules)
  get_property(_targets GLOBAL PROPERTY KAMATA_SIM_TARGET_LIST)
  set(_all_flags "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_DEBUG} ${CMAKE_CXX_FLAGS_RELEASE} ${CMAKE_CXX_FLAGS_RELWITHDEBINFO} ${CMAKE_CXX_FLAGS_MINSIZEREL}")
  foreach(t IN LISTS _targets)
    get_target_property(_opts ${t} COMPILE_OPTIONS)
    if(_opts)
      list(APPEND _all_flags ${_opts})
    endif()
    get_target_property(_ifopts ${t} INTERFACE_COMPILE_OPTIONS)
    if(_ifopts)
      list(APPEND _all_flags ${_ifopts})
    endif()
  endforeach()
  foreach(bad IN LISTS _KAMATA_FORBIDDEN_FLAGS)
    string(FIND "${_all_flags}" "${bad}" _pos)
    if(NOT _pos EQUAL -1)
      message(FATAL_ERROR "Forbidden floating-point flag '${bad}' reaches a simulation target (plan, section 6.1).")
    endif()
  endforeach()
  list(LENGTH _targets _n)
  message(STATUS "Compiler rules (6.1) checked on ${_n} simulation target(s)")
endfunction()
