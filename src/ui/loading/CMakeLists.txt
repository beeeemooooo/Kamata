# The "Now Loading" screen (D802): the game's wait while the demo loads (`0x24EBB8` state 3) and its animation (`0x245A88`) as pure logic over core and the view's plain data. Same rules as `ui`.
add_library(kamata_ui_loading STATIC loading_look.cpp loading_screen.cpp)
target_include_directories(kamata_ui_loading PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_ui_loading PUBLIC kamata_core kamata_view)
kamata_sim_target(kamata_ui_loading)
kamata_warnings(kamata_ui_loading)
kamata_sanitize(kamata_ui_loading)
