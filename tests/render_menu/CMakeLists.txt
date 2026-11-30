# The menus' layer builder's tests (docs/K8_PLAN.md 3.6, lane R): the builder over made-up frames (`render_menu_builder_unit`, always) and over the oracle's own calls at the owner's resolutions and aspect ratios
# (`menu_layer_unit`: needs the disc and KAMATA_MENU_TRACES, skipped with exit 77 without them). The support library turns a trace tick into a `view::MenuCallFrame` and the executable into the builder's art.
add_library(kamata_render_menu_support STATIC menu_support.cpp)
target_include_directories(kamata_render_menu_support PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kamata_render_menu_support PUBLIC kamata_core kamata_view kamata_assets kamata_render_menu kamata_menu_trace)
kamata_warnings(kamata_render_menu_support)
kamata_sanitize(kamata_render_menu_support)

kamata_add_test(render_menu_builder_unit kamata_render_menu_builder_tests SOURCES menu_builder_test.cpp LIBS kamata_core kamata_view kamata_render_menu)

add_executable(kamata_menu_layer_tests menu_layer_trace_test.cpp)
target_link_libraries(kamata_menu_layer_tests PRIVATE kamata_render_menu_support)
kamata_warnings(kamata_menu_layer_tests)
kamata_sanitize(kamata_menu_layer_tests)
# Not under ASan (test review 2026-11-24): pure float and vector maths over every tick of every trace, 2,353 s there; the builder unit and the walks run the same code under ASan. Tier-gate (tests/TestTiers.cmake).
if(NOT KAMATA_SANITIZE)
  add_test(NAME menu_layer_unit COMMAND kamata_menu_layer_tests)
  set_tests_properties(menu_layer_unit PROPERTIES SKIP_RETURN_CODE 77 LABELS "disc;oracle-data")
endif()

# The anchors' decision against the algorithm it replaced (K10 car selection): the same anchors for random frames.
kamata_add_test(render_menu_anchor_decision_unit kamata_render_menu_anchor_decision_tests SOURCES menu_anchor_decision_test.cpp LIBS kamata_core kamata_view kamata_render_menu)

# The opening's layers over made-up data (docs/formats/MENU_INTRO.md).
kamata_add_test(render_menu_intro_unit kamata_render_menu_intro_tests SOURCES menu_intro_test.cpp LIBS kamata_core kamata_view kamata_render_menu)
kamata_add_test(render_menu_ending_cards_unit kamata_render_menu_ending_cards_tests SOURCES menu_ending_cards_test.cpp LIBS kamata_core kamata_view kamata_render_menu)   # K8: the ending's title cards, ticker, glow and beams
kamata_add_test(render_menu_ending_unit kamata_render_menu_ending_tests SOURCES menu_ending_test.cpp LIBS kamata_core kamata_view kamata_render_menu)   # K8: the ending's pictures and bars

# The course card's 3D view (K8 U6): the camera and projection against the game's blocks of one tick, the camera on its path, the strips' culls and alpha.
kamata_add_test(render_menu_course_card_unit kamata_render_menu_course_card_tests SOURCES course_card_view_test.cpp LIBS kamata_core kamata_render_menu)

# The dot lattice's arithmetic over made-up words.
kamata_add_test(render_menu_lattice_unit kamata_render_menu_lattice_tests SOURCES menu_lattice_test.cpp LIBS kamata_core kamata_render_menu)
