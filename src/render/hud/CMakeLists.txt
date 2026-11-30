# The HUD's drawing side (K3 R5): what the 2D layer is made of for the race HUD, and the check of the HUD target the layer is drawn into (`hud_coverage`). It will draw `view::HudFacts` with the game's own art (`assets/hud`); like the
# frontend it is a pure function to plain data under the simulation's float rules, so its output hashes the same on both compilers (V7), and it links no graphics API.
add_library(kamata_render_hud STATIC needle_angle.cpp hud_fade.cpp hud_layout.cpp hud_two_player.cpp hud_signs.cpp hud_countdown.cpp hud_posed_mesh.cpp hud_time_signs.cpp hud_layer.cpp hud_shapes.cpp hud_coverage.cpp)
target_include_directories(kamata_render_hud PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_hud PUBLIC kamata_core kamata_view kamata_assets kamata_render_frontend)
kamata_sim_target(kamata_render_hud)
kamata_warnings(kamata_render_hud)
kamata_sanitize(kamata_render_hud)
