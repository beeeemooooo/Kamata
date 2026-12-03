# Shows a picture of the game's screen (640 x 448 times a whole number) on an output of any size, 4:3 and centred on black: the last step of the passes that draw a screen of their own (the Namco logo,
# the screens outside the race).
include(Shaders)
add_library(kamata_render_picture_resolve STATIC picture_resolve.cpp)
target_include_directories(kamata_render_picture_resolve PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_picture_resolve PUBLIC kamata_render_hud_scale kamata_render_frontend kamata_rhi kamata_core)
kamata_warnings(kamata_render_picture_resolve)
kamata_sanitize(kamata_render_picture_resolve)
kamata_shaders(kamata_render_picture_resolve
  INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/shaders
  SHARED_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/picture_resolve_layout.h ${CMAKE_SOURCE_DIR}/src/render/post/shaders/box_resolve.hlsli)
kamata_bake_shader(kamata_render_picture_resolve ${CMAKE_CURRENT_SOURCE_DIR}/shaders/picture_resolve.hlsl main_vs vs_6_5 g_picture_resolve_vs)
kamata_bake_shader(kamata_render_picture_resolve ${CMAKE_CURRENT_SOURCE_DIR}/shaders/picture_resolve.hlsl main_ps ps_6_5 g_picture_resolve_ps)
