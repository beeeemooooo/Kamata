# The pass that draws the Namco logo (K3b logo L3): its own picture pair with the feedback of the first phase, shown on the output by the picture resolve. Records to the RHI, so it is a target of its own
# beside the pure draw list (src/render/frontend/logo_draw.h).
include(Shaders)
# The field's encoding is pure (no graphics API), so it is a target of its own and tested on the CPU.
add_library(kamata_render_logo_plan STATIC plan/logo_field.cpp plan/logo_glow.cpp)
target_include_directories(kamata_render_logo_plan PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_logo_plan PUBLIC kamata_render_frontend kamata_core)
kamata_warnings(kamata_render_logo_plan)
kamata_sanitize(kamata_render_logo_plan)

add_library(kamata_render_logo_pass STATIC logo_pass.cpp logo_art.cpp logo_recorder.cpp detail/logo_model_draw.cpp detail/logo_glow_draw.cpp)
target_include_directories(kamata_render_logo_pass PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_logo_pass PUBLIC kamata_render_logo_plan kamata_render_picture_resolve kamata_render_frontend kamata_render_targets kamata_rhi kamata_core)
kamata_warnings(kamata_render_logo_pass)
kamata_sanitize(kamata_render_logo_pass)
kamata_shaders(kamata_render_logo_pass
  INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/shaders
  SHARED_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/logo_layout.h ${CMAKE_SOURCE_DIR}/src/rhi/shaders/rhi_samplers.hlsli)
kamata_bake_shader(kamata_render_logo_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/logo.hlsl main_vs vs_6_5 g_logo_vs)
kamata_bake_shader(kamata_render_logo_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/logo.hlsl main_ps ps_6_5 g_logo_ps)
kamata_bake_shader(kamata_render_logo_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/logo_model.hlsl main_vs vs_6_5 g_logo_model_vs)
kamata_bake_shader(kamata_render_logo_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/logo_model.hlsl main_base_ps ps_6_5 g_logo_model_base_ps)
kamata_bake_shader(kamata_render_logo_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/logo_model.hlsl main_environment_ps ps_6_5 g_logo_model_environment_ps)
kamata_bake_shader(kamata_render_logo_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/logo_glow.hlsl main_vs vs_6_5 g_logo_glow_vs)
kamata_bake_shader(kamata_render_logo_pass ${CMAKE_CURRENT_SOURCE_DIR}/shaders/logo_glow.hlsl main_ps ps_6_5 g_logo_glow_ps)
