# Presentation (K3 plan 3.5, R4): the pacer's decisions are pure (plan/: integer time, no graphics API, built under the simulation's float rules so that V7 can
# compare timings on both compilers); the Presenter interface and the presenters that stand behind it link the RHI.
add_library(kamata_render_pacer STATIC plan/pacer.cpp plan/refresh_monitor.cpp plan/rate_stepper.cpp plan/refresh_snap.cpp)
target_include_directories(kamata_render_pacer PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_pacer PUBLIC kamata_core)
kamata_sim_target(kamata_render_pacer)
kamata_warnings(kamata_render_pacer)
kamata_sanitize(kamata_render_pacer)

add_library(kamata_render_present STATIC deterministic_presenter.cpp swapchain_presenter.cpp frame_log_collector.cpp)
target_include_directories(kamata_render_present PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_present PUBLIC kamata_render_pacer kamata_render_frame_log kamata_rhi kamata_core)
kamata_warnings(kamata_render_present)
kamata_sanitize(kamata_render_present)

# The frame log: its record, CSV and the gates read from it (pure, integer; the file sink is the host's, `perf` is kamatatool's).
add_library(kamata_render_frame_log STATIC plan/frame_log.cpp plan/frame_gates.cpp)
target_include_directories(kamata_render_frame_log PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_frame_log PUBLIC kamata_core)
kamata_sim_target(kamata_render_frame_log)
kamata_warnings(kamata_render_frame_log)
kamata_sanitize(kamata_render_frame_log)
