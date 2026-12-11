# The settings menu over a race (settings plan S3, src/host/settings_overlay.h and src/host/live/overlay_pictures.h): its page is drawn over the frozen picture with the game's own fonts and sprites (the pixel hashes
# below, a shot of the deterministic run: `--shot 99 --settings-menu-at 100:3[:PAGE]` is the picture of tick 99, held, with the menu up), and opening and closing the menu changes neither the replay hash nor the
# audio hash (the same on the windowed run is checked by host_settings_hold, a gate test). Needs the disc (77 without it) and a device.
#   -DKAMATA=<exe>  -DWORK=<scratch folder>
if(NOT DEFINED ENV{KAMATA_DISC_FOLDER} AND NOT DEFINED ENV{KAMATA_DISC_CHD})
  message(STATUS "skipped: neither KAMATA_DISC_FOLDER nor KAMATA_DISC_CHD is set")
  cmake_language(EXIT 77)
endif()

# The pictures of tick 99 with the menu up on its Display page (page 0) and its Other page (page 3), measured on the first run of this test (docs/BASELINES.md).
set(_pixel_page0 a3a7d9c67a4b3c1c)   # 2026-12-09: fix/menu-edge-glitches (the information panel's last unit on a layer wider than 640); was 49054c89f23831ae. 2026-12-09: unify (PR 629), the lean shaders and the DOF fold on D3D12; was 698760947e04efa7. 2026-12-07: the Display page's "Far chase camera" row (PR 617); was a3dcb2c98a1d9a2c
set(_pixel_page3 0f5953fc95183b7a)   # 2026-12-09: fix/menu-edge-glitches (as page 0); was 4e19997b24ecec54. 2026-12-09: unify (PR 629); was a068bc9de7ccfbf3

file(MAKE_DIRECTORY "${WORK}")

# What a deterministic run printed: its replay hash, its audio hash and (with --shot) the pixel hash of the shot.
function(read_det prefix output)
  string(REGEX MATCH "deterministic run: ([0-9]+) pictures drawn[^\n]*replay hash ([0-9a-f]+)" _unused "${output}")
  set(pictures "${CMAKE_MATCH_1}")
  set(replay "${CMAKE_MATCH_2}")
  string(REGEX MATCH "sound: [0-9]+ ticks, audio hash ([0-9a-f]+)" _unused "${output}")
  set(audio "${CMAKE_MATCH_1}")
  string(REGEX MATCH "pixel hash ([0-9a-f]+)" _unused "${output}")
  set(pixel "${CMAKE_MATCH_1}")
  if(pictures STREQUAL "" OR replay STREQUAL "" OR audio STREQUAL "" OR pixel STREQUAL "")
    message(FATAL_ERROR "no pictures, replay hash, audio hash or pixel hash in the run's output:\n${output}")
  endif()
  set(${prefix}_pictures "${pictures}" PARENT_SCOPE)
  set(${prefix}_replay "${replay}" PARENT_SCOPE)
  set(${prefix}_audio "${audio}" PARENT_SCOPE)
  set(${prefix}_pixel "${pixel}" PARENT_SCOPE)
endfunction()

function(run_det output_var)
  execute_process(COMMAND "${KAMATA}" --race --shot 99 ${ARGN} RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  message(STATUS "${_out}${_err}")
  if(_err MATCHES "no graphics device:")
    cmake_language(EXIT 77)
  endif()
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "the run exited ${_rc}: ${ARGN}")
  endif()
  set(${output_var} "${_out}" PARENT_SCOPE)
endfunction()

run_det(_plain --out "${WORK}/plain.png")
read_det(plain "${_plain}")
foreach(_page 0 3)
  run_det(_menu --settings-menu-at 100:3:${_page} --out "${WORK}/menu${_page}.png")
  read_det(menu${_page} "${_menu}")
  if(NOT menu${_page}_replay STREQUAL plain_replay OR NOT menu${_page}_audio STREQUAL plain_audio)
    message(FATAL_ERROR "the menu on page ${_page} changed the race: replay ${plain_replay} -> ${menu${_page}_replay}, audio ${plain_audio} -> ${menu${_page}_audio}")
  endif()
  if(menu${_page}_pixel STREQUAL plain_pixel)
    message(FATAL_ERROR "the shot with the menu up on page ${_page} is the plain picture: the menu was not drawn")
  endif()
  # The held pictures are extra: the opening picture, one for each page turned and the two after them.
  math(EXPR _want "${plain_pictures} + 3 + ${_page}")
  if(NOT menu${_page}_pictures EQUAL _want)
    message(FATAL_ERROR "the run with the menu drew ${menu${_page}_pictures} pictures, ${_want} were expected (${plain_pictures} and the held ones)")
  endif()
endforeach()
if(_plain MATCHES "on Apple ")   # the stored hashes are the RTX's pictures (K13 slice 12): the Mac's are printed, not compared; the replay, audio, picture-count and "the menu was drawn" checks above held
  message(STATUS "host_settings_menu_shot: on an Apple GPU the pages hash ${menu0_pixel} (page 0) and ${menu3_pixel} (page 3); the stored ${_pixel_page0} and ${_pixel_page3} are the RTX's: not compared")
elseif(NOT menu0_pixel STREQUAL _pixel_page0 OR NOT menu3_pixel STREQUAL _pixel_page3)
  message(FATAL_ERROR "the menu's pictures changed: page 0 ${menu0_pixel} (was ${_pixel_page0}), page 3 ${menu3_pixel} (was ${_pixel_page3}); see ${WORK}/menu0.png and menu3.png")
endif()
