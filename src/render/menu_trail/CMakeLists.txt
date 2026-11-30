# The menus' passes that draw a picture the HUD pass shows as a bound picture: the course card's trail (K8 U6, docs/status/k8/u6-course-card-trail.md: two frame buffers that last from tick to tick, tinted and drawn
# into each tick) and the main menu's silhouette (menu_figure_pass.h: the posed figure's coverage). Records to the RHI, so it is a target of its own beside the pure records (src/render/frontend/course_card_trail.h,
# menu_figure_draw.h).
include(Shaders)
add_library(kamata_render_menu_trail STATIC course_card_trail_pass.cpp menu_figure_pass.cpp)
target_include_directories(kamata_render_menu_trail PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_menu_trail PUBLIC kamata_render_frontend kamata_render_hud_scale kamata_render_targets kamata_rhi kamata_core)
kamata_warnings(kamata_render_menu_trail)
kamata_sanitize(kamata_render_menu_trail)
kamata_shaders(kamata_render_menu_trail
  INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/shaders
  SHARED_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/menu_trail_layout.h)
kamata_bake_shader(kamata_render_menu_trail ${CMAKE_CURRENT_SOURCE_DIR}/shaders/course_card_trail.hlsl tint_vs vs_6_6 g_trail_tint_vs)
kamata_bake_shader(kamata_render_menu_trail ${CMAKE_CURRENT_SOURCE_DIR}/shaders/course_card_trail.hlsl tint_ps ps_6_6 g_trail_tint_ps)
kamata_bake_shader(kamata_render_menu_trail ${CMAKE_CURRENT_SOURCE_DIR}/shaders/course_card_trail.hlsl triangle_vs vs_6_6 g_trail_triangle_vs)
kamata_bake_shader(kamata_render_menu_trail ${CMAKE_CURRENT_SOURCE_DIR}/shaders/course_card_trail.hlsl triangle_ps ps_6_6 g_trail_triangle_ps)
kamata_bake_shader(kamata_render_menu_trail ${CMAKE_CURRENT_SOURCE_DIR}/shaders/menu_figure.hlsl figure_vs vs_6_6 g_figure_vs)
kamata_bake_shader(kamata_render_menu_trail ${CMAKE_CURRENT_SOURCE_DIR}/shaders/menu_figure.hlsl figure_ps ps_6_6 g_figure_ps)
