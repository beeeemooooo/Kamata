# V2 trail comparer: the library (the command is `kamatatool trail`).
add_library(kamata_trail_lib STATIC trail.cpp)
target_include_directories(kamata_trail_lib PUBLIC ${CMAKE_SOURCE_DIR}/tools)
target_link_libraries(kamata_trail_lib PUBLIC kamata_core)
kamata_sim_target(kamata_trail_lib)
kamata_warnings(kamata_trail_lib)
kamata_sanitize(kamata_trail_lib)
