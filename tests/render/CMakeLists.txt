# The renderer's frontend (src/render/frontend): CPU only, disc-free, no graphics API.
cmake_language(DEFER CALL kamata_declare_parallel_rules)  # the gpu tests below share the device (tests/CMakeLists.txt)
# One executable, one ctest test (layer2d_unit) for the frontend's units (the test review of 2026-11-24 merged 15 processes; each file is a suite, tests/suite_runner.h): the 2D layer, the frame,
# the scene, depth of field, colour grade, the cinematic's layer and cards, the logo, title and loading builders, the lamps, the props, the scenery's draws, the car frames (which also need kamata_sim).
kamata_add_test(layer2d_unit kamata_render_frontend_tests SOURCES frontend_units_main.cpp layer2d_test.cpp frame_test.cpp scene_test.cpp depth_of_field_test.cpp colour_grade_test.cpp
  cinematic_layer_test.cpp cinematic_card_draw_test.cpp logo_build_test.cpp logo_model_test.cpp title_build_test.cpp loading_build_test.cpp lamp_test.cpp prop_parts_test.cpp
  scenery_draws_test.cpp car_frames_test.cpp
  LIBS kamata_render_frontend kamata_sim)
# K9 RT1: the ray-traced world's CPU side (the geometry table, the frame's instances from the facts, the padding, the hash); links the raytrace module for the list's fill, makes no device.
kamata_add_test(render_rt_unit kamata_render_rt_tests SOURCES rt_unit_test.cpp LIBS kamata_render_frontend kamata_render_raytrace)
# RT lighting L2a (docs/status/rt/l2a.md): the course's normals, the sun at load and the lamp grid; disc-free, no device.
kamata_add_test(render_rt_lighting_unit kamata_render_rt_lighting_tests SOURCES rt_lighting_test.cpp LIBS kamata_render_frontend)
# K9 RT1 on the GPU: a tiny scene's structure built and compacted, a frame with ray tracing on and its check picture, the stream's refusals, the world retired under frames in flight (debug layer on; 77: no ray queries).
add_executable(kamata_rt_gpu_tests rt_gpu_test.cpp)
target_link_libraries(kamata_rt_gpu_tests PRIVATE kamata_tool_frame_submit kamata_render_execute kamata_render_raytrace kamata_render_frontend kamata_rhi kamata_core)
target_include_directories(kamata_rt_gpu_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests ${CMAKE_SOURCE_DIR}/tools/frame_submit)
kamata_warnings(kamata_rt_gpu_tests)
kamata_sanitize(kamata_rt_gpu_tests)
add_test(NAME render_rt_gpu COMMAND kamata_rt_gpu_tests)
set_tests_properties(render_rt_gpu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180 LABELS gpu)
# The frame and scene suites hold a dozen scenes and streams on the stack: ASan's larger frames overflow the default 1 MB (found 2026-11-09, msvc-asan); a megabyte more per rig is not worth restructuring the test.
kamata_large_stack(kamata_render_frontend_tests)
# docs/status/k8/memory.md P1: each texture's rectangle, the union over its samplers, and why one is kept whole.
# D65: the animated props' textures in the scene: the mesh items that read a patch split off in draw order, each variant cut to the box those triangles read, every board held, the refusals, the choice.
kamata_add_test(render_scene_animation_unit kamata_scene_animation_tests SOURCES scene_animation_test.cpp LIBS kamata_render_frontend)
kamata_add_test(render_material_signals_unit kamata_material_signals_tests SOURCES material_signals_test.cpp LIBS kamata_render_frontend)
kamata_add_test(render_material_table_unit kamata_material_table_tests SOURCES material_table_test.cpp LIBS kamata_render_frontend kamata_render_raytrace)
target_compile_definitions(kamata_material_table_tests PRIVATE KAMATA_MATERIALS_DIR="${CMAKE_SOURCE_DIR}/docs/materials")
kamata_add_test(render_texture_filtering_unit kamata_texture_filtering_tests SOURCES texture_filtering_test.cpp LIBS kamata_render_frontend)   # the player's texture filtering: the one mip pass, the cut-outs' coverage, the material flag, the hash rule and the load's decision
kamata_add_test(render_texture_crop_unit kamata_texture_crop_tests SOURCES texture_crop_test.cpp LIBS kamata_render_frontend)
kamata_add_test(render_texture_codec_unit kamata_texture_codec_tests SOURCES texture_codec_test.cpp LIBS kamata_render_texture_codec)
kamata_add_test(render_scene_compression_unit kamata_scene_compression_tests SOURCES scene_compression_test.cpp LIBS kamata_render_texture_codec)   # scene textures as BC7 colour and an exact alpha
# The same piece: a course texture expanded in a rectangle (assets::expandTextureRect) is the whole expansion cut, and its translucency read from the indices is the expansion's.
kamata_add_test(assets_texture_rect_unit kamata_texture_rect_tests SOURCES texture_rect_test.cpp LIBS kamata_render_frontend)
# The logo pass's plan (src/render/logo_pass/plan): the field and the glow, two suites of one executable.
kamata_add_test(logo_field_unit kamata_render_logo_plan_tests SOURCES logo_plan_units_main.cpp logo_field_test.cpp logo_glow_test.cpp LIBS kamata_render_logo_plan)
# Single-library tests stay alone: each proves its library stands on its own.
kamata_add_test(screen_quads_unit kamata_screen_quads_tests SOURCES screen_quads_test.cpp LIBS kamata_render_screen_quads)

# The race HUD's drawing side (src/render/hud): CPU only, disc-free. One executable, one ctest test (hud_needle_unit): the needle, the fade, the layout, the layer, the coverage, the shapes.
kamata_add_test(hud_needle_unit kamata_render_hud_tests SOURCES hud_units_main.cpp hud_needle_test.cpp hud_fade_test.cpp hud_layout_test.cpp hud_layer_test.cpp hud_coverage_test.cpp
  hud_shapes_test.cpp LIBS kamata_render_hud)
kamata_add_test(hud_scale_unit kamata_hud_scale_tests SOURCES hud_scale_test.cpp LIBS kamata_render_hud_scale)

# K10 deck pacing: the scene pass's parts, decided from the stream alone (no device).
kamata_add_test(render_scene_parts_unit kamata_scene_parts_tests SOURCES scene_parts_test.cpp LIBS kamata_render_scene_parts)
# K10 draw steps: the steps a pass state is drawn with, with and without the device's stencil-from-shader support (no device).
kamata_add_test(render_step_plan_unit kamata_step_plan_tests SOURCES step_plan_test.cpp LIBS kamata_render_step_plan)
# K13 performance round 6: the bounds of an item's alpha, from its vertices and the texels it can reach (what the items' steps are planned from, `makeItemSteps`). No device.
kamata_add_test(render_alpha_bounds_unit kamata_alpha_bounds_tests SOURCES alpha_bounds_test.cpp LIBS kamata_render_step_plan)

# K13 performance round 5: the scene pixel shader built with KAMATA_NO_DISCARD has no discard in its DXIL assembly (the no-discard builds' premise), the build with no defines being the control. No device; skipped with no DXC.
add_test(NAME render_scene_discard_unit COMMAND ${CMAKE_COMMAND} -DDXC=${KAMATA_DXC} -DSRC=${CMAKE_SOURCE_DIR}/src -DOUT=${CMAKE_CURRENT_BINARY_DIR}/scene_discard -P ${CMAKE_CURRENT_SOURCE_DIR}/scene_discard_check.cmake)
set_tests_properties(render_scene_discard_unit PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no DXC")

# The executor on the GPU: a scene made here drawn through buildFrame and execute on every hardware adapter, with the debug layer on, read back and
# compared with the shader's arithmetic. Exit code 77 (no adapter that can run the renderer) shows as skipped. Label gpu: `ctest -LE gpu` skips it.
add_executable(kamata_execute_tests execute_test.cpp)
target_link_libraries(kamata_execute_tests PRIVATE kamata_tool_frame_submit kamata_render_frame kamata_render_execute kamata_render_frontend kamata_rhi kamata_core)
target_include_directories(kamata_execute_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
kamata_warnings(kamata_execute_tests)
kamata_sanitize(kamata_execute_tests)
add_test(NAME render_execute_gpu COMMAND kamata_execute_tests)
set_tests_properties(render_execute_gpu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180 LABELS gpu)

# The skin shader's division (softReciprocal, integer arithmetic) on the GPU over all 2^32 floats against the CPU's divide, bit for bit, on every adapter: baked here with the skin pass's DXC flags.
include(Shaders)
add_executable(kamata_reciprocal_sweep_tests reciprocal_sweep_gpu_test.cpp)
target_link_libraries(kamata_reciprocal_sweep_tests PRIVATE kamata_rhi kamata_core)
kamata_warnings(kamata_reciprocal_sweep_tests)
kamata_sanitize(kamata_reciprocal_sweep_tests)
kamata_shaders(kamata_reciprocal_sweep_tests INCLUDE_DIRS ${CMAKE_SOURCE_DIR}/src/render/execute/shaders SHARED_HEADERS ${CMAKE_SOURCE_DIR}/src/render/execute/shaders/character_skin_math.hlsli)
kamata_bake_shader(kamata_reciprocal_sweep_tests ${CMAKE_CURRENT_SOURCE_DIR}/shaders/reciprocal_sweep.hlsl main_cs cs_6_5 g_reciprocal_sweep_cs DXC_ARGS -Gis -denorm preserve)
add_test(NAME render_reciprocal_sweep_gpu COMMAND kamata_reciprocal_sweep_tests)
set_tests_properties(render_reciprocal_sweep_gpu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS gpu)

# docs/status/k8/memory.md P1: a scene drawn with its textures whole and cut to what their draws sample gives the same colour target, bit for bit (edges, the last level's border, clamp, region clamp,
# the hardware's wrap and the shader's), on every adapter with the debug layer on.
add_executable(kamata_texture_crop_gpu_tests texture_crop_gpu_test.cpp)
target_link_libraries(kamata_texture_crop_gpu_tests PRIVATE kamata_tool_frame_submit kamata_render_execute kamata_render_frontend kamata_rhi kamata_core)
target_include_directories(kamata_texture_crop_gpu_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
kamata_warnings(kamata_texture_crop_gpu_tests)
kamata_sanitize(kamata_texture_crop_gpu_tests)
add_test(NAME render_texture_crop_gpu COMMAND kamata_texture_crop_gpu_tests)
set_tests_properties(render_texture_crop_gpu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180 LABELS gpu)
# Compressed scene textures on the GPU: BC7 colour and the R8 alpha plane read as the codec wrote them, the alpha exact (texture_compression_gpu_test.cpp).
add_executable(kamata_texture_compression_gpu_tests texture_compression_gpu_test.cpp)
target_link_libraries(kamata_texture_compression_gpu_tests PRIVATE kamata_tool_frame_submit kamata_rhi_test_hooks kamata_render_execute kamata_render_texture_codec kamata_render_frontend kamata_rhi kamata_core)
target_include_directories(kamata_texture_compression_gpu_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
kamata_warnings(kamata_texture_compression_gpu_tests)
kamata_sanitize(kamata_texture_compression_gpu_tests)
add_test(NAME render_texture_compression_gpu COMMAND kamata_texture_compression_gpu_tests)
set_tests_properties(render_texture_compression_gpu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180 LABELS gpu)

# The pass that draws the 2D layer (src/render/hud_pass), offscreen on every adapter with the debug layer on.
add_executable(kamata_hud_pass_tests hud_pass_test.cpp)
target_link_libraries(kamata_hud_pass_tests PRIVATE kamata_render_hud_pass kamata_render_execute kamata_render_post kamata_rhi kamata_core)
target_include_directories(kamata_hud_pass_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
kamata_warnings(kamata_hud_pass_tests)
kamata_sanitize(kamata_hud_pass_tests)
add_test(NAME render_hud_pass_gpu COMMAND kamata_hud_pass_tests)
set_tests_properties(render_hud_pass_gpu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180 LABELS gpu)

# The menus' course card trail (src/render/menu_trail, K8 U6), shown through the HUD pass's bound pictures, offscreen on every adapter with the debug layer on.
add_executable(kamata_course_card_trail_tests course_card_trail_test.cpp)
target_link_libraries(kamata_course_card_trail_tests PRIVATE kamata_render_menu_trail kamata_render_hud_pass kamata_render_execute kamata_render_post kamata_rhi kamata_core)
target_include_directories(kamata_course_card_trail_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
kamata_warnings(kamata_course_card_trail_tests)
kamata_sanitize(kamata_course_card_trail_tests)
add_test(NAME render_course_card_trail_gpu COMMAND kamata_course_card_trail_tests)
set_tests_properties(render_course_card_trail_gpu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180 LABELS gpu)

# The main menu's figure pass (src/render/menu_trail, K8), shown through the HUD pass's bound picture and through the menu recorder, offscreen on every adapter with the debug layer on.
add_executable(kamata_menu_figure_pass_tests menu_figure_pass_test.cpp)
target_link_libraries(kamata_menu_figure_pass_tests PRIVATE kamata_render_menu_trail kamata_render_frame kamata_render_hud_pass kamata_render_execute kamata_render_post kamata_rhi kamata_core)
target_include_directories(kamata_menu_figure_pass_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
kamata_warnings(kamata_menu_figure_pass_tests)
kamata_sanitize(kamata_menu_figure_pass_tests)
add_test(NAME render_menu_figure_pass_gpu COMMAND kamata_menu_figure_pass_tests)
set_tests_properties(render_menu_figure_pass_gpu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180 LABELS gpu)

# The pass that draws the Namco logo (src/render/logo_pass), offscreen on every adapter with the debug layer on.
add_executable(kamata_logo_pass_tests logo_pass_test.cpp)
target_link_libraries(kamata_logo_pass_tests PRIVATE kamata_render_logo_pass kamata_render_execute kamata_rhi kamata_core)
target_include_directories(kamata_logo_pass_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
kamata_warnings(kamata_logo_pass_tests)
kamata_sanitize(kamata_logo_pass_tests)
add_test(NAME render_logo_pass_gpu COMMAND kamata_logo_pass_tests)
set_tests_properties(render_logo_pass_gpu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180 LABELS gpu)

# The pass that draws a screen outside the race (src/render/screen_pass), offscreen on every adapter with the debug layer on.
add_executable(kamata_screen_pass_tests screen_pass_test.cpp)
target_link_libraries(kamata_screen_pass_tests PRIVATE kamata_render_screen_pass kamata_render_execute kamata_rhi kamata_core)
target_include_directories(kamata_screen_pass_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
kamata_warnings(kamata_screen_pass_tests)
kamata_sanitize(kamata_screen_pass_tests)
add_test(NAME render_screen_pass_gpu COMMAND kamata_screen_pass_tests)
set_tests_properties(render_screen_pass_gpu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180 LABELS gpu)

# The post passes (src/render/post): the temporal resolve's plan on the CPU, then the passes on the GPU (offscreen, every adapter, the debug layer on).
# The plan and the resolve's inputs are two suites of one executable (post_plan_unit).
kamata_add_test(post_plan_unit kamata_render_post_plan_tests SOURCES post_plan_units_main.cpp post_plan_test.cpp resolve_inputs_test.cpp LIBS kamata_render_post_plan)
add_executable(kamata_post_tests post_test.cpp)
target_link_libraries(kamata_post_tests PRIVATE kamata_render_post kamata_render_targets kamata_render_execute kamata_rhi kamata_core)
target_include_directories(kamata_post_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
kamata_warnings(kamata_post_tests)
kamata_sanitize(kamata_post_tests)
# The depth ramp the folded depth of field is checked over (a depth crossing the bands' edges inside the grid's cells): test only.
kamata_shaders(kamata_post_tests)
kamata_bake_shader(kamata_post_tests ${CMAKE_CURRENT_SOURCE_DIR}/shaders/depth_ramp.hlsl main_vs vs_6_5 g_depth_ramp_vs)
kamata_bake_shader(kamata_post_tests ${CMAKE_CURRENT_SOURCE_DIR}/shaders/depth_ramp.hlsl main_ps ps_6_5 g_depth_ramp_ps)
add_test(NAME render_post_gpu COMMAND kamata_post_tests)
set_tests_properties(render_post_gpu PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180 LABELS gpu)

# Presentation (src/render/present), no device is made, one executable (presenter_unit): the deterministic presenter, the presenter of a window on a fake swap chain and a fake clock, the collector
# that holds the frame log's rows until the GPU's times arrive, and the pacer's decisions on the CPU.
kamata_add_test(presenter_unit kamata_render_present_tests SOURCES present_units_main.cpp presenter_test.cpp swapchain_presenter_test.cpp frame_log_collector_test.cpp pacer_test.cpp
  LIBS kamata_render_present kamata_render_pacer)

# The frame log: its text, the host's file sink and the gates read from a log; then `kamatatool perf` over the logs this test writes (tests/perf_cli.cmake).
kamata_add_test(frame_log_unit kamata_frame_log_tests SOURCES frame_log_test.cpp LIBS kamata_render_frame_log kamata_frame_log_sink)
add_test(NAME perf_cli
  COMMAND ${CMAKE_COMMAND} -DFRAME_LOG_TESTS=$<TARGET_FILE:kamata_frame_log_tests> -DTOOL=$<TARGET_FILE:kamatatool>
          -DWORK=${CMAKE_CURRENT_BINARY_DIR}/perf_cli_tmp -P ${CMAKE_SOURCE_DIR}/tests/perf_cli.cmake)


# D103: the 18 car models of the disc hold no blend equation `convertCarMaterial` refuses. Skipped (77), never passed, without the disc.
kamata_add_test(render_car_blend_disc kamata_render_car_blend_disc_tests SOURCES car_blend_disc_test.cpp LIBS kamata_core kamata_assets kamata_render_frontend)
set_tests_properties(render_car_blend_disc PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120 LABELS disc)
