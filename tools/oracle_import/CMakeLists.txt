# The oracle's tick trace, Fukami's pad recording and the map between them (docs/formats/ORACLE_TRACE.md), and the
# replay file they make. A library of its own: kamatatool's command and the unit test use it, and K1's lockstep test
# reads traces through it. Headers are included as "oracle_import/...".
add_library(kamata_oracle_import STATIC
  oracle_sound.cpp oracle_sound_batch.cpp oracle_sound_census.cpp oracle_trace.cpp oracle_tree.cpp pad_log.cpp pad_map.cpp replay_from_oracle.cpp)
target_include_directories(kamata_oracle_import PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(kamata_oracle_import PUBLIC kamata_core)
kamata_sim_target(kamata_oracle_import)
kamata_warnings(kamata_oracle_import)
kamata_sanitize(kamata_oracle_import)
