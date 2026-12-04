# The hold of the windowed run in the flow's race (settings plan S1, src/host/run_hold.h; the gate of S1 in the whole flow, kept apart from `host_settings_hold` because the flow takes over a minute): the menus' path of
# `host_live_smoke` (tests/menus_flow_presses.cmake) held in the middle of the race, at flow tick 2400 (the race's first tick is about 2189), for 600 pictures. The replay hash and the flow's ticks are the stored ones of
# `host_live_smoke`; the audio hash of that race, FLOW_AUDIO, was measured with no hold on 2026-12-04 (docs/BASELINES.md). A hidden window, no sound device, no rumble; needs the disc (77 without it) and a device.
#   -DKAMATA=<exe> -DFLOW_HASH=<replay hash of the menus' race> -DFLOW_TICKS=<flow ticks> -DFLOW_AUDIO=<audio hash of the menus' race>
include(${CMAKE_CURRENT_LIST_DIR}/menus_flow_presses.cmake)
if(NOT DEFINED ENV{KAMATA_DISC_FOLDER} AND NOT DEFINED ENV{KAMATA_DISC_CHD})
  message(STATUS "skipped: neither KAMATA_DISC_FOLDER nor KAMATA_DISC_CHD is set")
  cmake_language(EXIT 77)
endif()
execute_process(COMMAND "${KAMATA}" --hidden --rate 240 --no-sound --no-rumble ${_menus_presses} --ticks ${_menus_race_ticks} --settings-hold 2400:600
                RESULT_VARIABLE _rc OUTPUT_VARIABLE _flow ERROR_VARIABLE _err)
message(STATUS "${_flow}${_err}")
if(_err MATCHES "no graphics device:")
  cmake_language(EXIT 77)
endif()
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "the held flow exited ${_rc}")
endif()
if(NOT _flow MATCHES "the player's race in place: ${_menus_race_ticks} ticks, replay hash ${FLOW_HASH}")
  message(FATAL_ERROR "the hold in the menus' race changed its replay hash (the stored one is ${FLOW_HASH}): ${_flow}")
endif()
if(NOT _flow MATCHES "flow: ${FLOW_TICKS} ticks, ")
  message(FATAL_ERROR "the hold in the menus' race changed the flow's ${FLOW_TICKS} ticks: ${_flow}")
endif()
if(NOT _flow MATCHES "sound: ${_menus_race_ticks} ticks, audio hash ${FLOW_AUDIO}")
  message(FATAL_ERROR "the hold in the menus' race changed its audio hash (the unheld one is ${FLOW_AUDIO}): ${_flow}")
endif()
