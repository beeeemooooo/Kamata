# The menus' test module (docs/K8_PLAN.md 3.6): one executable that runs a screen's machine against the oracle's menu trace, one ctest test per walk table, which runs every row of it except the rows listed below as covered by another row or a control (test trim 2026-11-24). It links the menus' libraries only
# (core, view, the kit); no simulation, no disc, no GPU. Traces are found by KAMATA_MENU_TRACES (the folder with one directory per trace); a row whose trace or executable is absent exits 77 (skipped, never passed).
# The trace reader is a library of its own: lane R's layer test and the trace player link it (`#include "menu/trace_reader.h"`, tests/ on the include path).
add_library(kamata_menu_trace STATIC trace_reader.cpp)
target_include_directories(kamata_menu_trace PUBLIC ${CMAKE_SOURCE_DIR}/tests)
target_compile_definitions(kamata_menu_trace PRIVATE _CRT_SECURE_NO_WARNINGS)
kamata_warnings(kamata_menu_trace)
kamata_sanitize(kamata_menu_trace)

add_executable(kamata_menu_tests main.cpp exe_image.cpp walk_table.cpp walk_run.cpp)
target_link_libraries(kamata_menu_tests PRIVATE kamata_menu_trace kamata_core kamata_view kamata_ui_menus)
target_include_directories(kamata_menu_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
target_compile_definitions(kamata_menu_tests PRIVATE KAMATA_MENU_WALKS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/walks" _CRT_SECURE_NO_WARNINGS)
kamata_sim_target(kamata_menu_tests)
kamata_warnings(kamata_menu_tests)
kamata_sanitize(kamata_menu_tests)

# The kit over made-up data: the list cursor, the colour table, the gauge, entering a screen, the fades, the state's hash.
kamata_add_test(menu_kit_unit kamata_menu_kit_tests SOURCES kit_test.cpp LIBS kamata_core kamata_view kamata_ui_menus)
kamata_large_stack(kamata_menu_kit_tests)   # main holds many MenuStates (80 KB each since the VS pool, D2009), each in its own slot under msvc-asan
kamata_add_test(menu_mode_pages_unit kamata_menu_mode_pages_tests SOURCES mode_pages_test.cpp LIBS kamata_core kamata_view kamata_ui_menus)
# The main menu's silhouette clock and the words of its request (motion, frame, ticks, fade) over made-up frame counts.
kamata_add_test(menu_silhouette_clock_unit kamata_menu_silhouette_clock_tests SOURCES silhouette_clock_test.cpp LIBS kamata_core kamata_view kamata_ui_menus)


# The music player's machine over made-up tracks and a scripted sound (wraps, repeat, panel, change, the way out) and its screen's pool.
kamata_add_test(menu_music_room_unit kamata_menu_music_room_tests SOURCES music_room_test.cpp LIBS kamata_core kamata_view kamata_ui_menus)
# The music player's machine against the oracle's words, sound calls and answers (W3's visit and a long run of tracks; docs/status/k8/music-player.md).
kamata_add_test(menu_music_room_trace kamata_menu_music_room_trace SOURCES music_room_trace_test.cpp exe_image.cpp LIBS kamata_menu_trace kamata_core kamata_view kamata_ui_menus)
target_include_directories(kamata_menu_music_room_trace PRIVATE ${CMAKE_SOURCE_DIR}/tests)
target_compile_definitions(kamata_menu_music_room_trace PRIVATE _CRT_SECURE_NO_WARNINGS)
set_tests_properties(menu_music_room_trace PROPERTIES SKIP_RETURN_CODE 77 LABELS oracle-data)

# The history entry and the award a results screen pushes, over a made-up record (K8 U6: the best lap's clamp, the time word by kind, the car byte, the nested best-lap call).
kamata_add_test(menu_results_history_unit kamata_menu_results_history_tests SOURCES results_history_test.cpp LIBS kamata_core kamata_view kamata_ui_menus)
kamata_add_test(menu_replay_overlay_unit kamata_menu_replay_overlay_tests SOURCES replay_overlay_test.cpp LIBS kamata_core kamata_view kamata_ui_menus)   # K8 RP: the overlay's branches W16 does not reach
kamata_add_test(menu_results_bank_unit kamata_menu_results_bank_tests SOURCES results_bank_test.cpp LIBS kamata_core kamata_view kamata_ui_menus)

# The card side over made-up data (K8 K6B): the store's feeding from a card file, and the load screen's empty-file, checksum and load branches over the recording store.
kamata_add_test(menu_card_unit kamata_menu_card_tests SOURCES card_test.cpp LIBS kamata_core kamata_view kamata_ui_menus)

# The status report's lifted inline rules over made-up values (U1a, ledger-rules part 2; header-only, so the test needs no screen code).
kamata_add_test(menu_status_rules_unit kamata_menu_status_rules_tests SOURCES status_rules_test.cpp LIBS kamata_core kamata_ui_menus)

# The status report's page records its glow as the oval race helper with its arguments (the glitch of a light wedge ending at the 4:3 edge of a wide window).
kamata_add_test(menu_status_report_page_unit kamata_menu_status_report_page_tests SOURCES status_report_page_test.cpp LIBS kamata_core kamata_view kamata_ui_menus)

# The registry against the ledger (a list generated into ledger_rows.h): every screen of the ledger has its row and says it is not ported.
kamata_add_test(menu_registry_unit kamata_menu_registry_tests SOURCES registry_test.cpp LIBS kamata_core kamata_view kamata_ui_menus)

# The K8 gate's small branches (the options' loading state is walked by no trace; the results' REPLAY and Grand Prix over and the load screen's cancel and empty card are also walked, W9d, W9e, W7c to W7e; the pause's Free Run, the dispatcher's mode with no results).
kamata_add_test(menu_gate_branches_unit kamata_menu_gate_branches_tests SOURCES gate_branches_test.cpp LIBS kamata_core kamata_view kamata_ui_menus)
kamata_large_stack(kamata_menu_gate_branches_tests)   # as the kit's: several MenuStates on main's stack under msvc-asan

# K10: the pause's retire page, its arrows (the `RaceTriangle` requests) and QUIT GP's leave to the main menu through the Grand Prix runner (docs/status/k10/retire.md).
kamata_add_test(menu_pause_retire_unit kamata_menu_pause_retire_tests SOURCES pause_retire_test.cpp LIBS kamata_core kamata_view kamata_ui_menus)

# A row is `row <screen> <first tick> <last tick>` in walks/<walk>.txt; the test of the walk is menu_walk_<walk>.
# Rows are read from `walks/<walk>.txt` and from every `walks/<walk>.d/<screen>.txt` (one file per screen).
# Rows that stay in the tables but get no test of their own (test review 2026-11-24, local/test-review-2026-11-24.md 3.1): each one's ticks are compared by another test, so its own test would add no assertion.
#  - contained: its tick range lies inside a bigger row of the same trace with the same or stronger options (record, polls, card, mirror), which compares every one of its ticks.
set(_walk_rows_contained
  W1_select_class_round W1_select_car_fadein W1_select_car_loads W1_select_car_list W1_select_car_colour W1_select_car_gearbox W1_select_car_engine
  W1_select_course                                    # all inside W1 runner_grand_prix (1650-2638, record on, polls 2222F4)
  W1_new_entry_difficulty                             # the same ticks as W1 new_entry_difficulty_record, which also compares the record
  W5e_factory_car_list                                # inside W5e factory_car (2331-4949), the same mirror
  W7_load_game_setup W7_load_game_card W7_load_game_choose   # inside W7 load_game (1080-1230), the same card and record
  W14_new_entry_names_overwrite W14_new_entry_names_exit_no  # inside W14 new_entry_names_card (1506-1830), which also checks the written card
)
#  - run by a control: --negative-control and --scene-control run the row plain first and fail if it fails (main.cpp), so the controls below are these rows' tests. The rows must stay in the tables:
#    the controls look them up.
set(_walk_rows_in_controls
  W1_main_menu                                        # menu_negative_control
  W42_results_dispatch W45_results_dispatch W46_results_dispatch W47_results_dispatch   # menu_negative_control_W42/45/46/47
  W42s_results_dispatch W43s_results_dispatch W44s_results_dispatch                     # menu_scene_control_W42s/43s/44s (W43s and W44s are also inside the W43 and W44 rows)
)
# One ctest test per walk (test cleanup 2026-12-04, local/test-review.md 2 #4): one process runs every row of the walk's table, which costs one trace and one executable image load
# per walk instead of one per row (5.7 s of start-up per row under ASan), and a failing row still prints its own line and message. The rows named above are passed to the run as `--except`.
file(GLOB _walk_files CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/walks/*.txt ${CMAKE_CURRENT_SOURCE_DIR}/walks/*.d/*.txt)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_walk_files})
set(_walks_with_tests "")
foreach(_file IN LISTS _walk_files)
  get_filename_component(_dir ${_file} DIRECTORY)
  get_filename_component(_dirname ${_dir} NAME)
  if(_dirname MATCHES "^(.+)\\.d$")
    set(_walk ${CMAKE_MATCH_1})
  else()
    get_filename_component(_walk ${_file} NAME_WE)
  endif()
  file(STRINGS ${_file} _lines)
  foreach(_line IN LISTS _lines)
    if(_line MATCHES "^row[ \t]+([A-Za-z0-9_]+)[ \t]+[0-9]+[ \t]+[0-9]+")
      set(_screen ${CMAKE_MATCH_1})
      if("${_walk}_${_screen}" IN_LIST _walk_rows_contained OR "${_walk}_${_screen}" IN_LIST _walk_rows_in_controls)
        list(APPEND _walk_rows_left_out "${_walk}_${_screen}")
        list(APPEND _walk_except_${_walk} ${_screen})
        continue()
      endif()
      list(APPEND _walks_with_tests ${_walk})
    endif()
  endforeach()
endforeach()
list(REMOVE_DUPLICATES _walks_with_tests)
foreach(_walk IN LISTS _walks_with_tests)
  set(_args --walk ${_walk})
  if(_walk_except_${_walk})
    string(REPLACE ";" "," _except "${_walk_except_${_walk}}")
    list(APPEND _args --except ${_except})
  endif()
  add_test(NAME menu_walk_${_walk} COMMAND kamata_menu_tests ${_args})
  set_tests_properties(menu_walk_${_walk} PROPERTIES SKIP_RETURN_CODE 77 LABELS oracle-data)
endforeach()
# A name in the two lists that matches no row (renamed or removed) is an error, not a silent no-op.
foreach(_row IN LISTS _walk_rows_contained _walk_rows_in_controls)
  if(NOT _row IN_LIST _walk_rows_left_out)
    message(FATAL_ERROR "tests/menu/CMakeLists.txt: the walk row ${_row} left out of the tests is in no walk table")
  endif()
endforeach()

# The comparison must be able to fail: one timer changed at the entry, the main menu's row must differ.
add_test(NAME menu_negative_control COMMAND kamata_menu_tests --walk W1 --screen main_menu --negative-control)
set_tests_properties(menu_negative_control PROPERTIES SKIP_RETURN_CODE 77 LABELS oracle-data)
# K8 results scenes (docs/status/k8/results-scenes.md): the Duel's rows (the winner scene W42, the class's challenge won W45, a lost race's records W46, the fifth opponent won W47) must notice each change of their entry. W43 and W44 cannot (their fade in sets the selection, their race
# reads no lap count the page shows, and W44's hint strip is redrawn), so they get the scene control below instead.
foreach(_walk W42 W45 W47)
  add_test(NAME menu_negative_control_${_walk} COMMAND kamata_menu_tests --walk ${_walk} --screen results_dispatch --negative-control)
  set_tests_properties(menu_negative_control_${_walk} PROPERTIES SKIP_RETURN_CODE 77 LABELS oracle-data)
endforeach()
# W46 (a lost Duel): its pages read no lap count they show (the place is not the first, so the box and the choice are the lost race's whatever the lap word), so the race word's control does not apply; the other four do.
add_test(NAME menu_negative_control_W46 COMMAND kamata_menu_tests --walk W46 --screen results_dispatch --negative-control --no-race-word-control)
set_tests_properties(menu_negative_control_W46 PROPERTIES SKIP_RETURN_CODE 77 LABELS oracle-data)
# The rows that start inside each scene (W42s, W43s, W44s: the same traces) must notice the scene's counter raised by one at their entry (`--scene-control`).
foreach(_walk W42s W43s W44s)
  add_test(NAME menu_scene_control_${_walk} COMMAND kamata_menu_tests --walk ${_walk} --screen results_dispatch --scene-control)
  set_tests_properties(menu_scene_control_${_walk} PROPERTIES SKIP_RETURN_CODE 77 LABELS oracle-data)
endforeach()
