# The title screen (D497): the game's title state machine (0x24EBB8) and its picture's arithmetic as pure logic over core and the view's plain data. Same rules as `ui`.
add_library(kamata_ui_title STATIC title_machine.cpp title_look.cpp title_stand_ins.cpp title_screen.cpp)
target_include_directories(kamata_ui_title PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_ui_title PUBLIC kamata_core kamata_view)
kamata_sim_target(kamata_ui_title)
kamata_warnings(kamata_ui_title)
kamata_sanitize(kamata_ui_title)
