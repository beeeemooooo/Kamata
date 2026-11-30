# V7 (K3 plan 1): `kamatatool gate-v7` over the user's disc, the designed default race (or the replay KAMATA_V7_REPLAY names): the race run three times (the load on 1 thread, again on
# 1 thread, on N threads), four frames of each tick at the fixed alpha table, every frame's command-stream hash and every tick's facts hash equal in the three. Exit 77 (skipped, never
# passed) when no disc is named by KAMATA_DISC_CHD or KAMATA_DISC_FOLDER. The two-compiler half is a comparison of this command's digests on `msvc-release` and `clangcl-release`
# (docs/status/k3-v4.md), because one process holds one compiler.
#   -DTOOL=<kamatatool> -DTICKS=<ticks of the race to run>
if(DEFINED ENV{KAMATA_DISC_CHD})
  set(_disc "$ENV{KAMATA_DISC_CHD}")
elseif(DEFINED ENV{KAMATA_DISC_FOLDER})
  set(_disc "$ENV{KAMATA_DISC_FOLDER}")
else()
  message(STATUS "no disc: skipped")
  cmake_language(EXIT 77)
endif()
set(_args "${_disc}" --ticks ${TICKS} --threads 8)
if(DEFINED ENV{KAMATA_V7_REPLAY})
  list(APPEND _args --replay "$ENV{KAMATA_V7_REPLAY}")
endif()
execute_process(COMMAND "${TOOL}" gate-v7 ${_args} RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
message(STATUS "${_out}${_err}")
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "kamatatool gate-v7 exited ${_rc}")
endif()
