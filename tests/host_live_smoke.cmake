# `kamata --race` in a window that is made and never shown (no flip on the owner's display), on a real adapter with the debug layer on: the loop must run the same ticks as the
# headless run (the replay hash of the designed default race over 120 ticks is equal), draw the pictures the pacer decided (4 to a tick at 240 a second: 480), and write a frame
# log that `kamatatool perf` reads with the GPU columns filled. Exit 77 (skipped) when no disc is named by KAMATA_DISC_CHD or KAMATA_DISC_FOLDER or no adapter can run it.
#   -DKAMATA=<exe> -DTOOL=<kamatatool exe> -DWORK=<dir> [-DADAPTER=<name>]
if(NOT DEFINED ENV{KAMATA_DISC_CHD} AND NOT DEFINED ENV{KAMATA_DISC_FOLDER})
  message(STATUS "no disc: skipped")
  cmake_language(EXIT 77)
endif()
file(MAKE_DIRECTORY "${WORK}")
set(_log "${WORK}/live_frames.csv")
file(REMOVE "${_log}")
file(REMOVE "${WORK}/recorded.krpl")
set(_adapter_args "")
if(ADAPTER)
  set(_adapter_args --adapter "${ADAPTER}")
endif()

execute_process(COMMAND "${KAMATA}" --race --headless --ticks 120 RESULT_VARIABLE _rc OUTPUT_VARIABLE _headless ERROR_VARIABLE _err)
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "kamata --race --headless exited ${_rc}:\n${_headless}${_err}")
endif()
string(REGEX MATCH "replay hash ([0-9a-f]+)" _unused "${_headless}")
set(_expected "${CMAKE_MATCH_1}")
if(NOT _expected)
  message(FATAL_ERROR "no replay hash in the headless output:\n${_headless}")
endif()

execute_process(COMMAND "${KAMATA}" --race --hidden --rate 240 --ticks 120 --debug --frame-log "${_log}" --record "${WORK}/recorded.krpl" ${_adapter_args} --expect ${_expected}
                RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
message(STATUS "${_out}${_err}")
if(_err MATCHES "no graphics device:")
  message(STATUS "no adapter could run the renderer: skipped")
  cmake_language(EXIT 77)
endif()
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "the windowed run exited ${_rc} (the replay hash must be ${_expected}, the headless run's)")
endif()
if(NOT _out MATCHES "windowed run: 480 pictures drawn")
  message(FATAL_ERROR "the pacer decided 480 pictures (4 to a tick, 120 ticks): ${_out}")
endif()

# The same run was recorded (`--record`, K5 B): the file, run headless through the command line, has the live run's replay hash (V3, with the wiring of the windowed run: the recorder built from the
# session's words, the file written, the replay read back). The pads of a hidden run are idle, so this proves the file and its header, not an analog stick (`host_replay_record` does that).
if(NOT _out MATCHES "recorded 120 ticks to ")
  message(FATAL_ERROR "the windowed run did not say it recorded its 120 ticks: ${_out}")
endif()
execute_process(COMMAND "${KAMATA}" --race "${WORK}/recorded.krpl" --headless --expect ${_expected} RESULT_VARIABLE _rc OUTPUT_VARIABLE _replayed ERROR_VARIABLE _err)
message(STATUS "${_replayed}${_err}")
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "the recorded run, replayed headless, did not give the live run's replay hash ${_expected} (exit ${_rc})")
endif()

execute_process(COMMAND "${TOOL}" perf "${_log}" --period-ns 4166666 RESULT_VARIABLE _rc OUTPUT_VARIABLE _perf ERROR_VARIABLE _err)
message(STATUS "${_perf}")
if(NOT _rc EQUAL 0 AND NOT _rc EQUAL 1)
  message(FATAL_ERROR "kamatatool perf could not read the frame log (${_rc}): ${_err}")
endif()
if(NOT _perf MATCHES "frames +480")
  message(FATAL_ERROR "the frame log has not 480 rows: ${_perf}")
endif()
string(REGEX MATCH "gpu_scene_mean_ns +([0-9]+)" _unused "${_perf}")
if(NOT CMAKE_MATCH_1 OR CMAKE_MATCH_1 EQUAL 0)
  message(FATAL_ERROR "the GPU's time of the scene pass is not in the frame log: ${_perf}")
endif()

# The window changes size in the middle of the run (a hidden window made another size after 100 pictures): the swap chain, the recorder's sized part and the builder's frames are
# made again for it, the run goes on to the same ticks and the same replay hash, and says it resized once. The debug layer finds a buffer still in use or a size left behind.
execute_process(COMMAND "${KAMATA}" --race --hidden --rate 240 --ticks 120 --debug --resize-at 100 800x600 ${_adapter_args} --expect ${_expected}
                RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
message(STATUS "${_out}${_err}")
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "the run with a resize exited ${_rc} (the replay hash must be ${_expected})")
endif()
if(NOT _out MATCHES "480 pictures drawn.* 1 resizes")
  message(FATAL_ERROR "the run did not draw its 480 pictures and resize once: ${_out}")
endif()

# The whole flow in a window that is never shown (K5-B; the game's menus since fast boot C): the logo, the cinematic's skip, the title, the menus' entry behind "Now Loading" (the menus load on a worker that starts
# with the entry, and the hidden run waits for them at its tick 92), the menus' Grand Prix path, the wait for the race, the race, the game's pause over it (drawn through the HUD pass) and its RETIRE, the race again, and its
# recording, on a real adapter with the debug layer on, which finds a menu drawn into a target in the wrong state. The presses: tests/menus_flow_presses.cmake. The race in place is the menus' choice (the first and
# only race of the run: since P2 no default race is prepared at the start); the retire starts it again in place, so the one file holds both runs.
include(${CMAKE_CURRENT_LIST_DIR}/menus_flow_presses.cmake)
file(REMOVE "${WORK}/flow.krpl")
execute_process(COMMAND "${KAMATA}" --hidden --rate 240 --debug ${_menus_presses} --ticks ${_menus_race_ticks} --no-sound --no-rumble
                --record "${WORK}/flow.krpl" ${_adapter_args} RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
message(STATUS "${_out}${_err}")
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "the scripted flow exited ${_rc}")
endif()
if(NOT _out MATCHES "menus: [0-9]+ sprites, [0-9]+ fonts and the tables from the disc in [0-9.]+ s \\(the worker's own load, started at the menus' entry; the entry waited [0-9.]+ s for it\\)")
  message(FATAL_ERROR "the menus were not loaded on the worker: ${_out}")
endif()
if(NOT _out MATCHES "flow: [0-9]+ ticks, ${_menus_race_ticks} of them the race's")
  message(FATAL_ERROR "the flow did not count the race's ${_menus_race_ticks} ticks: ${_out}")
endif()
if(NOT _out MATCHES "1 races? recorded; the flow ended in the race" OR NOT EXISTS "${WORK}/flow.krpl")
  message(FATAL_ERROR "the menus' race was not recorded (the menus' path did not reach it): ${_out}")
endif()
if(DEFINED FLOW_HASH AND NOT _out MATCHES "the player's race in place: ${_menus_race_ticks} ticks, replay hash ${FLOW_HASH}")
  message(FATAL_ERROR "the menus' race did not give the stored replay hash ${FLOW_HASH} (host_fast_boot_determinism holds the same at one thread): ${_out}")
endif()
if(DEFINED FLOW_TICKS AND NOT _out MATCHES "flow: ${FLOW_TICKS} ticks, ")
  message(FATAL_ERROR "the flow did not run the stored ${FLOW_TICKS} ticks (the menus' entry moved?): ${_out}")
endif()

# The menus' race of that run (its pause and retire in it) replays from its file to the hash the live run printed for it: the recorder, the per-tick pause byte and the stage's wiring in the flow, as the first smoke run does for the race alone.
string(REGEX MATCH "the player's race in place: [0-9]+ ticks, replay hash ([0-9a-f]+)" _unused "${_out}")
set(_flow_hash "${CMAKE_MATCH_1}")
execute_process(COMMAND "${KAMATA}" --race "${WORK}/flow.krpl" --headless --expect ${_flow_hash} RESULT_VARIABLE _rc OUTPUT_VARIABLE _replayed ERROR_VARIABLE _err)
message(STATUS "${_replayed}${_err}")
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "the flow's race, replayed headless, did not give the live run's replay hash ${_flow_hash} (exit ${_rc})")
endif()
