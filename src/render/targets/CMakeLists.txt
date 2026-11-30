# The scene's render targets, shared by the executor (which draws into them) and the post passes (which read them), and the helper that uploads the pictures a pass samples for its life (the HUD's sheets, the logo's images).
add_library(kamata_render_targets STATIC scene_targets.cpp picture_upload.cpp)
target_include_directories(kamata_render_targets PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_targets PUBLIC kamata_rhi kamata_core)
kamata_warnings(kamata_render_targets)
kamata_sanitize(kamata_render_targets)
