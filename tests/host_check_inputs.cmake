# The inputs of the temporal resolve on every picture of a run (K3 plan section 1, "first-frame TAA inputs"): `kamata --race --deterministic --check-inputs` reads back the jittered
# colour, the motion vectors, the reactive mask and the HUD target after each picture and checks them (render/post/plan/resolve_inputs.h, render/hud/hud_coverage.h), and the depth
# target's presence. The designed default race has a camera from its first tick (the race-start flyover's), so a run of TICKS ticks checks TICKS pictures (one picture to a tick); the test wants all of
# them. Exit 77 (skipped) with no disc or no adapter.
#   -DKAMATA=<exe> [-DADAPTER=<name>]
if(NOT DEFINED ENV{KAMATA_DISC_CHD} AND NOT DEFINED ENV{KAMATA_DISC_FOLDER})
  message(STATUS "no disc: skipped")
  cmake_language(EXIT 77)
endif()
set(_adapter_args "")
if(ADAPTER)
  set(_adapter_args --adapter "${ADAPTER}")
endif()
set(TICKS 200)
execute_process(COMMAND "${KAMATA}" --race --deterministic --check-inputs --ticks ${TICKS} --debug ${_adapter_args}
                RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
message(STATUS "${_out}${_err}")
if(_err MATCHES "no graphics device:")
  message(STATUS "no adapter could run the renderer: skipped")
  cmake_language(EXIT 77)
endif()
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "the check of the resolve's inputs exited ${_rc}")
endif()
set(_want ${TICKS})
if(NOT _out MATCHES "checked on ([0-9]+) pictures" OR NOT CMAKE_MATCH_1 EQUAL _want)
  message(FATAL_ERROR "the inputs were not checked on ${_want} pictures: ${_out}")
endif()
