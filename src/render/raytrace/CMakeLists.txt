# The ray-traced world (K9 RT1, docs/status/k9/rt1.md): the bottom-level structures of a scene, the frame's top-level structure, the instance list and the check picture. Links the RHI and the frontend (the scene's
# geometry table and the stream's ray-tracing record are the frontend's); the executor links this, so nothing here includes the executor. Nothing of it is made unless ray tracing is on.
include(Shaders)
add_library(kamata_render_raytrace STATIC ray_trace_scene.cpp rt_instance_list.cpp rt_debug_pass.cpp)
target_include_directories(kamata_render_raytrace PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_raytrace PUBLIC kamata_render_frontend kamata_rhi kamata_core)
kamata_warnings(kamata_render_raytrace)
kamata_sanitize(kamata_render_raytrace)
kamata_shaders(kamata_render_raytrace
  INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/shaders ${CMAKE_CURRENT_SOURCE_DIR}
  SHARED_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/rt_layout.h)
kamata_bake_shader(kamata_render_raytrace ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rt_debug.hlsl main_cs cs_6_5 g_rt_debug_cs)
# The look checkpoint's shadow test (K9, docs/status/k9/look-check.md).
target_sources(kamata_render_raytrace PRIVATE rt_shadow_pass.cpp)
kamata_bake_shader(kamata_render_raytrace ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rt_shadow.hlsl main_vs vs_6_5 g_rt_shadow_vs)
kamata_bake_shader(kamata_render_raytrace ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rt_shadow.hlsl main_ps ps_6_5 g_rt_shadow_ps)
# The local lights (K9 RT2 part 2; Kamata's addition).
target_sources(kamata_render_raytrace PRIVATE rt_light_pass.cpp)
kamata_bake_shader(kamata_render_raytrace ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rt_lights.hlsl main_vs vs_6_5 g_rt_lights_vs)
kamata_bake_shader(kamata_render_raytrace ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rt_lights.hlsl main_ps ps_6_5 g_rt_lights_ps)
