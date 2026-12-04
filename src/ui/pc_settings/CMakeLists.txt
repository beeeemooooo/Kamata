# Kamata's own drawing layer for the PC settings menu (docs/SETTINGS_PLAN.md S0): our strings and the game's sprites as calls of a `view::MenuCallFrame`. Plain data over core and view, no game address.
add_library(kamata_ui_pc_settings STATIC draw.cpp page.cpp)
target_include_directories(kamata_ui_pc_settings PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_ui_pc_settings PUBLIC kamata_core kamata_view)
kamata_sim_target(kamata_ui_pc_settings)
kamata_warnings(kamata_ui_pc_settings)
kamata_sanitize(kamata_ui_pc_settings)
