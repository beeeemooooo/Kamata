# The pass that draws a screen outside the race (the title; later the loading screen and the menus): a `ScreenDraw` into a picture of the game's screen, shown on the output by the picture resolve. Records
# to the RHI, so it is a target of its own beside the pure draw list (src/render/frontend/screen_draw.h).
include(Shaders)
# The draw's encoding is pure (no graphics API), so it is a target of its own and tested on the CPU.
add_library(kamata_render_screen_quads STATIC detail/screen_quads.cpp)
target_include_directories(kamata_render_screen_quads PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_screen_quads PUBLIC kamata_render_frontend kamata_core)
kamata_warnings(kamata_render_screen_quads)
kamata_sanitize(kamata_render_screen_quads)

add_library(kamata_render_screen_pass STATIC screen_pass.cpp screen_recorder.cpp)
target_include_directories(kamata_render_screen_pass PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_screen_pass PUBLIC kamata_render_screen_quads kamata_render_picture_resolve kamata_render_frontend kamata_render_targets kamata_rhi kamata_core)
kamata_warnings(kamata_render_screen_pass)
kamata_sanitize(kamata_render_screen_pass)
kamata_shaders(kamata_render_screen_pass
  INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/shaders
  SHARED_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/screen_layout.h ${CMAKE_SOURCE_DIR}/src/rhi/shaders/rhi_samplers.hlsli)
kamata_bake_shader(kamata_render_screen_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/screen.hlsl main_vs vs_6_5 g_screen_vs)
kamata_bake_shader(kamata_render_screen_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/screen.hlsl main_ps ps_6_5 g_screen_ps)
