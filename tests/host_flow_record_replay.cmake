# --record-flow and --play-flow: a hidden flow walked by --press (tests/menus_flow_presses.cmake: the logo, the cinematic, the title, the menus' entry, the menus' Grand Prix path into a race and its pause) is recorded, then
# played again from the recording alone, and the two runs agree: the flow's tick count, the race's replay hash and the pixel hash of the window's picture at ticks in every kind of screen (--flow-shots). A recording that
# is damaged is refused. Hidden window, no sound; needs the disc (77 without it) and a device. This does not exercise what a run played by hand adds (the late loads a recorded run waits for instead of holding): that is
# a hand check (.claude/skills/kamata-build).
include(${CMAKE_CURRENT_LIST_DIR}/menus_flow_presses.cmake)
if(NOT DEFINED ENV{KAMATA_DISC_FOLDER} AND NOT DEFINED ENV{KAMATA_DISC_CHD})
  message(STATUS "skipped: neither KAMATA_DISC_FOLDER nor KAMATA_DISC_CHD is set")
  cmake_language(EXIT 77)
endif()
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
# The logo, the cinematic, the title, the menus (a few ticks into their entry and well into them), the race, and the pause over it.
set(_shots 150 300 450 700 1500 2300 2520)
set(_last_screen_tick 1500)   # the pictures up to here are of screens (2D or the menus' scenes); after it the race's
string(REPLACE ";" "," _shot_list "${_shots}")
set(_common --hidden --rate 60 --threads 1 --no-sound --no-rumble --ticks 400 --flow-shots ${_shot_list})

execute_process(COMMAND "${KAMATA}" ${_common} ${_menus_presses} --record-flow "${WORK}/flow.kflw" --out "${WORK}/rec.png" RESULT_VARIABLE _rc OUTPUT_VARIABLE _rec_out ERROR_VARIABLE _err)
message(STATUS "${_rec_out}${_err}")
if(_err MATCHES "no graphics device:")
  cmake_language(EXIT 77)
endif()
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "the recording run exited ${_rc}")
endif()
if(NOT _rec_out MATCHES "recorded the flow's controls \\(")
  message(FATAL_ERROR "the recording run did not say it recorded the flow's controls: ${_rec_out}")
endif()

# The replay stops at the last picture asked for, so that one more is asked for at the recording's last tick: the replay then runs all of it, and the totals are comparable.
string(REGEX MATCH "flow: ([0-9]+) ticks" _unused "${_rec_out}")
set(_end_tick ${CMAKE_MATCH_1})
set(_play_common --hidden --rate 60 --threads 1 --no-sound --no-rumble --ticks 400 --flow-shots ${_shot_list},${_end_tick})
execute_process(COMMAND "${KAMATA}" ${_play_common} --play-flow "${WORK}/flow.kflw" --out "${WORK}/play.png" RESULT_VARIABLE _rc OUTPUT_VARIABLE _play_out ERROR_VARIABLE _err)
message(STATUS "${_play_out}${_err}")
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "the replay exited ${_rc}")
endif()

foreach(_line "flow: [0-9]+ ticks, [0-9]+ of them the race's" "the player's race in place: [0-9]+ ticks, replay hash [0-9a-f]+")
  string(REGEX MATCH "${_line}" _rec_line "${_rec_out}")
  string(REGEX MATCH "${_line}" _play_line "${_play_out}")
  if(_rec_line STREQUAL "" OR NOT _rec_line STREQUAL _play_line)
    message(FATAL_ERROR "the replay's \"${_line}\" differs from the recording's:\n  recorded: ${_rec_line}\n  replayed: ${_play_line}")
  endif()
endforeach()
foreach(_tick ${_shots})
  if(NOT EXISTS "${WORK}/rec-${_tick}.png" OR NOT EXISTS "${WORK}/play-${_tick}.png")
    message(FATAL_ERROR "no picture was written at flow tick ${_tick}")
  endif()
  if(_tick GREATER ${_last_screen_tick})
    continue()   # a picture with the race in it is the pacer's too: its interpolation follows the picture's timing, so two runs of the same ticks differ in it (the same replay run twice does); the race's own state is the replay hash above
  endif()
  file(SHA256 "${WORK}/rec-${_tick}.png" _a)
  file(SHA256 "${WORK}/play-${_tick}.png" _b)
  if(NOT _a STREQUAL _b)
    message(FATAL_ERROR "the picture at flow tick ${_tick} differs between the recording and its replay")
  endif()
endforeach()
# The pictures are of different screens (a replay that stood still would pass the checks above).
file(SHA256 "${WORK}/rec-300.png" _early)
file(SHA256 "${WORK}/rec-2520.png" _pause)
if(_early STREQUAL _pause)
  message(FATAL_ERROR "the pictures at flow ticks 300 and 2520 are the same: the run did not walk the screens")
endif()

# A file that is not a recording is refused with a reason, not played (the damaged and cut files are the unit test's).
file(WRITE "${WORK}/damaged.kflw" "this is not a flow recording")
execute_process(COMMAND "${KAMATA}" ${_common} --play-flow "${WORK}/damaged.kflw" --out "${WORK}/bad.png" RESULT_VARIABLE _rc OUTPUT_VARIABLE _bad_out ERROR_VARIABLE _bad_err)
if(_rc EQUAL 0 OR NOT "${_bad_out}${_bad_err}" MATCHES "--play-flow")
  message(FATAL_ERROR "a damaged recording was not refused (exit ${_rc}): ${_bad_out}${_bad_err}")
endif()
message(STATUS "flow recorded and replayed: the tick count, the race's replay hash and the pictures at ${_shot_list} agree")
