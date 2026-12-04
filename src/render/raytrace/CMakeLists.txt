# The ray-traced world (K9 RT1, docs/status/k9/rt1.md): the bottom-level structures of a scene, the frame's top-level structure, the instance list and the check picture. Links the RHI and the frontend (the scene's
# geometry table and the stream's ray-tracing record are the frontend's); the executor links this, so nothing here includes the executor. Nothing of it is made unless ray tracing is on.
include(Shaders)
add_library(kamata_render_raytrace STATIC ray_trace_scene.cpp rt_instance_list.cpp rt_debug_pass.cpp rt_material_palette.cpp)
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
# RT lighting L2a: the load-time bake of the course's light (Kamata's addition).
target_sources(kamata_render_raytrace PRIVATE rt_bake.cpp)
kamata_bake_shader(kamata_render_raytrace ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rt_bake.hlsl main_cs cs_6_5 g_rt_bake_cs)
kamata_bake_shader(kamata_render_raytrace ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rt_bake.hlsl main_bounce_cs cs_6_5 g_rt_bake_bounce_cs)
# RT lighting L3: the objects' probe pass (Kamata's addition).
target_sources(kamata_render_raytrace PRIVATE rt_probe_pass.cpp rt_object_light.cpp)
kamata_bake_shader(kamata_render_raytrace ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rt_probe.hlsl main_cs cs_6_5 g_rt_probe_cs)
# RT lighting L4: the dynamic light's pass (the cars' lights and the lamps' shadows from objects, after the scene's pass; Kamata's addition).
set_property(TARGET kamata_render_raytrace APPEND PROPERTY KAMATA_SHADER_SHARED_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rt_dynamic_light.hlsli)
target_sources(kamata_render_raytrace PRIVATE rt_dynamic_pass.cpp)
kamata_bake_shader(kamata_render_raytrace ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rt_dynamic.hlsl main_vs vs_6_5 g_rt_dynamic_vs)
kamata_bake_shader(kamata_render_raytrace ${CMAKE_CURRENT_SOURCE_DIR}/shaders/rt_dynamic.hlsl main_ps ps_6_5 g_rt_dynamic_ps)
