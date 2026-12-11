# The pass that draws the 2D layer into the HUD target (K3 R5): records to the RHI, so it is a target of its own beside the pure layout (src/render/hud).
include(Shaders)
# The scale and snap rules the pass follows: pure (no graphics API), so they are tested on the CPU.
add_library(kamata_render_hud_scale STATIC scale/hud_scale.cpp scale/hud_bands.cpp)
target_include_directories(kamata_render_hud_scale PUBLIC ${CMAKE_SOURCE_DIR}/src)
kamata_warnings(kamata_render_hud_scale)
kamata_sanitize(kamata_render_hud_scale)

add_library(kamata_render_hud_pass STATIC hud_pass.cpp)
target_include_directories(kamata_render_hud_pass PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_hud_pass PUBLIC kamata_render_hud_scale kamata_render_frontend kamata_render_post kamata_assets kamata_rhi kamata_core)
kamata_warnings(kamata_render_hud_pass)
kamata_sanitize(kamata_render_hud_pass)
kamata_shaders(kamata_render_hud_pass
  INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/shaders
  SHARED_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/hud_pass_layout.h ${CMAKE_SOURCE_DIR}/src/rhi/shaders/rhi_samplers.hlsli ${CMAKE_SOURCE_DIR}/src/render/post/shaders/box_resolve.hlsli)
kamata_bake_shader(kamata_render_hud_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/hud.hlsl main_vs vs_6_5 g_hud_vs)
kamata_bake_shader(kamata_render_hud_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/hud.hlsl main_ps ps_6_5 g_hud_ps)
kamata_bake_shader(kamata_render_hud_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/hud.hlsl main_ps_opaque ps_6_5 g_hud_ps_opaque)
kamata_bake_shader(kamata_render_hud_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/hud.hlsl main_vs_triangle vs_6_5 g_hud_vs_triangle)
kamata_bake_shader(kamata_render_hud_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/hud.hlsl main_ps_triangle ps_6_5 g_hud_ps_triangle)
kamata_bake_shader(kamata_render_hud_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/hud.hlsl main_ps_triangle_opaque ps_6_5 g_hud_ps_triangle_opaque)
kamata_bake_shader(kamata_render_hud_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/hud.hlsl main_ps_scale ps_6_5 g_hud_ps_scale)
kamata_bake_shader(kamata_render_hud_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/hud.hlsl main_ps_triangle_scale ps_6_5 g_hud_ps_triangle_scale)
kamata_bake_shader(kamata_render_hud_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/hud.hlsl main_ps_add ps_6_5 g_hud_ps_add)
kamata_bake_shader(kamata_render_hud_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/hud.hlsl main_ps_triangle_add ps_6_5 g_hud_ps_triangle_add)
kamata_bake_shader(kamata_render_hud_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/hud.hlsl main_vs_resolve vs_6_5 g_hud_vs_resolve)
kamata_bake_shader(kamata_render_hud_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/hud.hlsl main_ps_resolve_lean ps_6_5 g_hud_ps_resolve_lean)
