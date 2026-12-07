# The menus' pictures as stored pixel hashes (K9 gate item 9; BASELINES "K9 off-path baselines" section 1): the menus have no command-stream hash and the other menus tests compare region measures against the oracle, so
# nothing else notices a K9 (or any) change that moves a menus pixel. `kamata --menus --shot T --size 1280x720` at the no-press ticks 400 and 900 (pixel and frame hash), and the Grand Prix walk of
# host_menu_sheen_shot (Start every 30 ticks to 1290, Right at 435) at its ticks 435, 1113 and 1254. A pixel hash is the rasteriser's of the adapter it was taken on: the values are held only when the run says it drew
# on "NVIDIA GeForce RTX 5070 Ti" (the adapter of the stored values); any other adapter prints its hashes and the test passes. Exit 77 (skipped) with no disc or no adapter.
#   -DKAMATA=<exe> -DWORK=<dir>
if(NOT DEFINED ENV{KAMATA_DISC_CHD} AND NOT DEFINED ENV{KAMATA_DISC_FOLDER})
  message(STATUS "no disc: skipped")
  cmake_language(EXIT 77)
endif()
set(_adapter "NVIDIA GeForce RTX 5070 Ti")
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

function(run_menus out_var)
  execute_process(COMMAND "${KAMATA}" --menus ${ARGN} RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  message(STATUS "${_out}${_err}")
  if(_err MATCHES "no graphics device:" OR _out MATCHES "no graphics device:")
    message(STATUS "no adapter could run the renderer: skipped")
    cmake_language(EXIT 77)
  endif()
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "kamata --menus ${ARGN} exited ${_rc}")
  endif()
  set(${out_var} "${_out}" PARENT_SCOPE)
endfunction()

# The no-press pictures: the single-shot line names the adapter, the pixel hash and the frame hash.
foreach(_pin IN ITEMS "400|dbb21719fcbd2b98|4f60df685d6dabca" "900|5038667085a98b94|8be71f1517a217fb")
  string(REPLACE "|" ";" _pin "${_pin}")
  list(GET _pin 0 _tick)
  list(GET _pin 1 _pixel)
  list(GET _pin 2 _frame)
  run_menus(_out --shot ${_tick} --size 1280x720 --out "${WORK}/idle-${_tick}.png")
  string(REGEX MATCH "on ([^,]+), pixel hash ([0-9a-f]+), frame hash ([0-9a-f]+)" _unused "${_out}")
  if(NOT CMAKE_MATCH_1 STREQUAL _adapter)
    message(STATUS "tick ${_tick} drew on '${CMAKE_MATCH_1}', not on the adapter of the stored hashes: not compared")
  elseif(NOT CMAKE_MATCH_2 STREQUAL _pixel OR NOT CMAKE_MATCH_3 STREQUAL _frame)
    message(FATAL_ERROR "menus tick ${_tick}: pixel hash ${CMAKE_MATCH_2} (stored ${_pixel}), frame hash ${CMAKE_MATCH_3} (stored ${_frame})")
  endif()
  set(_drew_on "${CMAKE_MATCH_1}")
endforeach()

# The Grand Prix walk's three pictures (one run, --shots): pixel hashes per tick, held on the same adapter as the single shots above drew on.
set(_presses "")
foreach(_t RANGE 30 1290 30)
  list(APPEND _presses --press start@${_t})
endforeach()
list(APPEND _presses --press right@435)
run_menus(_out --shot 1254 --shots 435,1113,1254 --size 1280x720 --out "${WORK}/walk.png" ${_presses})
if(_drew_on STREQUAL _adapter)
  foreach(_pin IN ITEMS "435|dd5a5da4521f946d" "1113|326f18fa9679afb3" "1254|cc80330b4b204780")
    string(REPLACE "|" ";" _pin "${_pin}")
    list(GET _pin 0 _tick)
    list(GET _pin 1 _pixel)
    string(REGEX MATCH "tick ${_tick} [^\n]*pixel hash ([0-9a-f]+)" _unused "${_out}")
    if(NOT CMAKE_MATCH_1 STREQUAL _pixel)
      message(FATAL_ERROR "menus walk tick ${_tick}: pixel hash ${CMAKE_MATCH_1}, stored ${_pixel}")
    endif()
  endforeach()
  message(STATUS "the menus' five stored pictures are the stored ones on ${_adapter}")
endif()

# K10 retire (docs/status/k10/retire.md): the Grand Prix's race chosen by the menus (Start every 30 ticks to 900), paused at its tick 900, RETIRE, and its retire page at race tick 1690 (the page's counter 229,
# RETRY selected): the choice's arrows are drawn (two triangles: pass 2's inner arrow is flat at this moment of the pulse, and its packet with the pause's tail packet are the two calls not drawn), and the
# picture's pixel hash on the adapter of the stored values.
set(_retire_presses "")
foreach(_t RANGE 30 900 30)
  list(APPEND _retire_presses --press start@${_t})
endforeach()
run_menus(_retire_out --screen runner_grand_prix ${_retire_presses} --shot 900 --shot-race 1690 --size 1280x720 --out "${WORK}/retire.png"
          --race-press start@900 --race-press down@1010 --race-press down@1030 --race-press start@1060)
if(NOT _retire_out MATCHES "2 calls not drawn \\(all primitives\\), 2 triangles" OR NOT _retire_out MATCHES "cursor 0 counter 229 state 3")
  message(FATAL_ERROR "the retire page at race tick 1690 does not draw its arrows (or is not the page at counter 229)")
endif()
if(_drew_on STREQUAL _adapter)
  string(REGEX MATCH "race tick 1690 [^\n]*pixel hash ([0-9a-f]+)" _unused "${_retire_out}")
  if(NOT CMAKE_MATCH_1 STREQUAL "b79437cf7afee1c7")
    message(FATAL_ERROR "the retire page at race tick 1690: pixel hash ${CMAKE_MATCH_1}, stored b79437cf7afee1c7")
  endif()
endif()
message(STATUS "the retire page draws its arrows")

# K10 deck pacing: the menus' 3D scenes drawn in command lists (three parts, forced on these small scenes of about 100 draws by a part of weight 20) are the same pictures: the walk's three pixel hashes
# equal the one-list run's, on any adapter (the two runs are compared with each other, and with the stored pins on the adapter that has them).
run_menus(_parts_out --shot 1254 --shots 435,1113,1254 --size 1280x720 --out "${WORK}/walk-parts.png" ${_presses} --scene-parts 3 --scene-part-weight 20)
foreach(_t IN ITEMS 435 1113 1254)
  string(REGEX MATCH "tick ${_t} [^\n]*pixel hash ([0-9a-f]+)" _unused "${_out}")
  set(_one "${CMAKE_MATCH_1}")
  string(REGEX MATCH "tick ${_t} [^\n]*pixel hash ([0-9a-f]+)" _unused "${_parts_out}")
  if(NOT _one OR NOT CMAKE_MATCH_1 STREQUAL _one)
    message(FATAL_ERROR "menus walk tick ${_t} in three parts: pixel hash ${CMAKE_MATCH_1}, in one list ${_one}")
  endif()
endforeach()
message(STATUS "the menus' walk drawn in three parts equals the one-list run")

# D1679 (2026-12-06): the options' brightness page through the main menu (Options, then its fifth item): its bars (sprites 0x32 and 0x33) are entry 799's rounded cells, as the oracle's frame t-1800 of W2
# shows, not entry 800's slivers. The pin: the page is screen 10 and its picture's pixel hash on the adapter of the stored values.
set(_bright_presses --press down@158 --press down@166 --press down@174 --press down@182 --press confirm@202
                    --press down@350 --press down@360 --press down@370 --press down@380 --press confirm@420)
run_menus(_bright_out --shot 800 --size 640x448 --out "${WORK}/brightness.png" ${_bright_presses})
if(NOT _bright_out MATCHES "screen 10, state 0")
  message(FATAL_ERROR "the brightness page was not reached: ${_bright_out}")
endif()
string(REGEX MATCH "on ([^,]+), pixel hash ([0-9a-f]+), frame hash ([0-9a-f]+)" _unused "${_bright_out}")
if(CMAKE_MATCH_1 STREQUAL _adapter AND NOT CMAKE_MATCH_2 STREQUAL "5d32075315575a05")
  message(FATAL_ERROR "the brightness page: pixel hash ${CMAKE_MATCH_2}, stored 5d32075315575a05 (the bars must be entry 799's cells)")
endif()
message(STATUS "the brightness page draws the bars of entry 799")

# D1679: the sound page (Options, its third item) by the same path: its marks (sprite 0x88), labels and bars at the default levels, as the oracle's W2 frame t-1250.
set(_sound_presses --press down@158 --press down@166 --press down@174 --press down@182 --press confirm@202
                   --press down@350 --press down@360 --press confirm@400)
run_menus(_sound_out --shot 800 --size 640x448 --out "${WORK}/sound.png" ${_sound_presses})
if(NOT _sound_out MATCHES "screen 8, state 0")
  message(FATAL_ERROR "the sound page was not reached: ${_sound_out}")
endif()
string(REGEX MATCH "on ([^,]+), pixel hash ([0-9a-f]+), frame hash ([0-9a-f]+)" _unused "${_sound_out}")
if(CMAKE_MATCH_1 STREQUAL _adapter AND NOT CMAKE_MATCH_2 STREQUAL "b1b4c1142eb1d505")
  message(FATAL_ERROR "the sound page: pixel hash ${CMAKE_MATCH_2}, stored b1b4c1142eb1d505")
endif()
message(STATUS "the sound page draws as stored")
