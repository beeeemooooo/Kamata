# The renderer's executor: records a command stream to the RHI (K3 plan 3.4). The only part of src/render that links the RHI; the frontend
# beside it does not. The scene shader is baked at build time by DXC (cmake/Shaders.cmake).
include(Shaders)
# The scene pass's parts (K10 deck pacing): the split of a stream's draws into command lists, from the stream alone. No device: the executor and its tests link it.
add_library(kamata_render_scene_parts STATIC scene_parts.cpp)
target_include_directories(kamata_render_scene_parts PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_scene_parts PUBLIC kamata_render_frontend kamata_core)
kamata_warnings(kamata_render_scene_parts)
kamata_sanitize(kamata_render_scene_parts)
# The steps a pass state is drawn with (K10 draw steps): decided from the state and one device fact. No device: the pipelines and the test link it.
add_library(kamata_render_step_plan STATIC alpha_bounds.cpp car_split.cpp item_geometry.cpp step_plan.cpp)
target_include_directories(kamata_render_step_plan PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_step_plan PUBLIC kamata_render_frontend kamata_core)
kamata_warnings(kamata_render_step_plan)
kamata_sanitize(kamata_render_step_plan)
add_library(kamata_render_execute STATIC background_fill.cpp bc7_gpu_encoder.cpp character_skin_pass.cpp executor.cpp gpu_scene.cpp pipelines.cpp readback.cpp texture_encode_device.cpp)
target_include_directories(kamata_render_execute PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_execute PUBLIC kamata_render_step_plan kamata_render_scene_parts kamata_render_frontend kamata_render_texture_codec kamata_render_raytrace kamata_render_targets kamata_rhi kamata_core)
kamata_warnings(kamata_render_execute)
kamata_sanitize(kamata_render_execute)
kamata_shaders(kamata_render_execute
  INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/shaders
  SHARED_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/execute_layout.h ${CMAKE_CURRENT_SOURCE_DIR}/character_skin_layout.h ${CMAKE_CURRENT_SOURCE_DIR}/shaders/character_skin_math.hlsli ${CMAKE_SOURCE_DIR}/src/rhi/shaders/rhi_samplers.hlsli)
# The character's skinning must equal the CPU's float for float: IEEE strictness (no fused multiply-add, no reordering), see the shader's header.
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/character_skin.hlsl main_cs cs_6_5 g_character_skin_cs DXC_ARGS -Gis -denorm preserve)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_vs vs_6_5 g_scene_vs)
# The BC7 encoder on the GPU (bc7_gpu_encoder.h): its tables are generated from the vendored bc7decomp (tools/study/gen_bc7_tables.py).
set_property(TARGET kamata_render_execute APPEND PROPERTY KAMATA_SHADER_SHARED_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/bc7_encode_layout.h ${CMAKE_CURRENT_SOURCE_DIR}/shaders/bc7_tables.hlsli)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/bc7_encode.hlsl main_cs cs_6_5 g_bc7_encode_cs)
# K10 draw steps: the same pixel shader writing the stencil reference of its pixel (SV_StencilRef), for a device that allows it (rhi::Caps::shaderStencilRef): a band pair of the pass states is one draw with it.
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_ps ps_6_5 g_scene_sref_ps DXC_ARGS -DKAMATA_STENCIL_REF=1)
# K13 performance rounds 3 and 4 (every backend since the PC's A/B, owner 2026-12-09): the builds of the pixel shader the plain steps draw with, without the halo and glare code (KAMATA_NO_OVERLAY; they have entry points
# of their own), with no discard for the steps that take every pixel (KAMATA_NO_DISCARD), and for the draws that are not a car's (KAMATA_WORLD_MODE). The variants above and below keep the halo and glare code, which they never run.
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_ps ps_6_5 g_scene_lean_ps DXC_ARGS -DKAMATA_NO_OVERLAY=1)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_ps ps_6_5 g_scene_lean_nd_ps DXC_ARGS -DKAMATA_NO_OVERLAY=1 -DKAMATA_NO_DISCARD=1)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_ps ps_6_5 g_scene_world_ps DXC_ARGS -DKAMATA_NO_OVERLAY=1 -DKAMATA_WORLD_MODE=1)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_ps ps_6_5 g_scene_world_nd_ps DXC_ARGS -DKAMATA_NO_OVERLAY=1 -DKAMATA_NO_DISCARD=1 -DKAMATA_WORLD_MODE=1)
# K13 performance round 6: the world's two builds again for the materials whose two axes both repeat or both clamp (KAMATA_SIMPLE_WRAP: no wrap by hand, no region code in the program).
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_ps ps_6_5 g_scene_world_simple_ps DXC_ARGS -DKAMATA_NO_OVERLAY=1 -DKAMATA_WORLD_MODE=1 -DKAMATA_SIMPLE_WRAP=1)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_ps ps_6_5 g_scene_world_simple_nd_ps DXC_ARGS -DKAMATA_NO_OVERLAY=1 -DKAMATA_NO_DISCARD=1 -DKAMATA_WORLD_MODE=1 -DKAMATA_SIMPLE_WRAP=1)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl halo_ps ps_6_5 g_scene_halo_ps)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl glare_ps ps_6_5 g_scene_glare_ps)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/background_fill.hlsl main_vs vs_6_5 g_background_fill_vs)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/background_fill.hlsl main_ps ps_6_5 g_background_fill_ps)
# The look checkpoint's ray-traced reflection variant of the scene shader (K9, docs/status/k9/look-check.md): the same file compiled with KAMATA_RT_REFLECT, used only for a car's environment pass when ray-traced reflections are on.
set_property(TARGET kamata_render_execute APPEND PROPERTY KAMATA_SHADER_SHARED_HEADERS ${CMAKE_SOURCE_DIR}/src/render/raytrace/shaders/rt_reflect.hlsli ${CMAKE_SOURCE_DIR}/src/render/raytrace/rt_layout.h)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_vs vs_6_5 g_scene_rt_vs DXC_ARGS -DKAMATA_RT_REFLECT=1)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_ps ps_6_5 g_scene_rt_ps DXC_ARGS -DKAMATA_RT_REFLECT=1)
# RT lighting (L2a, docs/status/rt/l2a.md): the same file compiled with KAMATA_RT_LIGHTING, which reads the course's baked light from a second vertex buffer; used for the course's textured surfaces only when RT lighting is on.
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_vs vs_6_5 g_scene_lit_vs DXC_ARGS -DKAMATA_RT_LIGHTING=1)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_ps ps_6_5 g_scene_lit_ps DXC_ARGS -DKAMATA_RT_LIGHTING=1)
# RT lighting (L2b): the reflection variant of the pixel shader whose hits on the course read the baked light (the vertex shader is the reflection variant's).
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_ps ps_6_5 g_scene_rt_hits_ps DXC_ARGS -DKAMATA_RT_REFLECT=1 -DKAMATA_RT_LIGHTING_HITS=1)
# RT lighting L3 (docs/status/rt/l3.md): the objects' light. The same file compiled with KAMATA_RT_OBJECTS (plus the reflection variant's world position): the vertex shader of every car-shaded pass, and two pixel shaders,
# without and with the ray-traced reflections of the environment passes (whose hits on the course read the baked light).
set_property(TARGET kamata_render_execute APPEND PROPERTY KAMATA_SHADER_SHARED_HEADERS ${CMAKE_SOURCE_DIR}/src/render/raytrace/shaders/rt_object_light.hlsli ${CMAKE_SOURCE_DIR}/src/render/raytrace/shaders/rt_probe_layout.hlsli)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_vs vs_6_5 g_scene_obj_vs DXC_ARGS -DKAMATA_RT_OBJECTS=1)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_ps ps_6_5 g_scene_obj_ps DXC_ARGS -DKAMATA_RT_OBJECTS=1)
kamata_bake_shader(kamata_render_execute ${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.hlsl main_ps ps_6_5 g_scene_obj_rt_ps DXC_ARGS -DKAMATA_RT_OBJECTS=1 -DKAMATA_RT_REFLECT=1 -DKAMATA_RT_LIGHTING_HITS=1)
