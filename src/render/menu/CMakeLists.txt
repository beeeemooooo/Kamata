# The menus' frame as a 2D layer (K8 U0b, docs/K8_PLAN.md 3.5): `view::MenuCallFrame` to `render::Layer2d`, anchored for any aspect ratio. Plain data in and out, under the simulation's float rules; it links no graphics API
# and no `assets`: the art arrives as `MenuLayerArt`, the strings through a lookup.
add_library(kamata_render_menu STATIC course_card_view.cpp menu_anchor.cpp menu_camera.cpp menu_ending_cards.cpp menu_ending_layer.cpp menu_intro_layer.cpp menu_layer.cpp menu_figure.cpp menu_lattice.cpp menu_race_helpers.cpp menu_text.cpp)
target_include_directories(kamata_render_menu PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_menu PUBLIC kamata_core kamata_view kamata_render_frontend)
kamata_sim_target(kamata_render_menu)
kamata_warnings(kamata_render_menu)
kamata_sanitize(kamata_render_menu)
