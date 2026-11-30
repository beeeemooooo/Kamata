# The frame recorder (K3 G slice 2a): the executor's scene passes, the temporal resolve, the HUD's pass and the composition recorded as one frame into any RGBA8 target.
# It links the RHI (it makes the targets and records the passes); the pure decisions it makes use of (the resolve's plan, the pacer) are in their own plan libraries.
add_library(kamata_render_frame STATIC frame_recorder.cpp menu_recorder.cpp dissolve_recorder.cpp)
target_include_directories(kamata_render_frame PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_frame PUBLIC kamata_render_execute kamata_render_post kamata_render_hud_pass kamata_render_menu_trail kamata_render_targets kamata_render_frame_log kamata_rhi kamata_core)
target_link_libraries(kamata_render_frame PRIVATE kamata_profile)
kamata_warnings(kamata_render_frame)
kamata_sanitize(kamata_render_frame)
