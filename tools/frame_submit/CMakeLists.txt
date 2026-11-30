# One command stream drawn on its own (frame_submit.h, D71): header only, for kamatatool and the GPU tests that draw a frame without a presenter.
add_library(kamata_tool_frame_submit INTERFACE)
target_include_directories(kamata_tool_frame_submit INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kamata_tool_frame_submit INTERFACE kamata_render_execute kamata_rhi kamata_core)
