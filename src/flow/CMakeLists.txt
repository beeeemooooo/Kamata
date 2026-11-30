# The game's mode machine (register D489): which screen runs, one tick at a time, and the C library's random state it hands from one screen to the next. Sits on core alone;
# the host includes it. No SDL, no device, no clock: a test steps it with fake screens.
add_library(kamata_flow STATIC flow.cpp)
target_include_directories(kamata_flow PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_flow PUBLIC kamata_core)
kamata_sim_target(kamata_flow)
kamata_warnings(kamata_flow)
kamata_sanitize(kamata_flow)
