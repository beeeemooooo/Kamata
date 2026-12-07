# The loader: what the stages read, made from the user's game files (plan, section 6; docs/ARCHITECTURE.md). Depends on core, sim and
# assets; it reads no file itself: the host (or a test) hands it bytes and the assets layer's parsed records.
add_library(kamata_load STATIC camera_constants_load.cpp car_body_load.cpp car_sound_load.cpp car_sound_records.cpp car_model_load.cpp course_load.cpp data_tables_load.cpp decibel_levels.cpp disc_game.cpp engine_bank_load.cpp entry_reader.cpp sound_clips_load.cpp dj_package_load.cpp sound_levels_load.cpp sound_load.cpp sound_ranges_load.cpp sound_streams_load.cpp draw_data_load.cpp fog_data_load.cpp scenery_data_load.cpp intro_path_load.cpp game_constants_load.cpp grid_order.cpp light_data_load.cpp
  pad_data_load.cpp race_data_load.cpp race_rules_load.cpp race_selection.cpp race_tables_load.cpp reflection_data_load.cpp specification_load.cpp)
target_include_directories(kamata_load PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_load PUBLIC kamata_core kamata_sim kamata_assets)
kamata_sim_target(kamata_load)
kamata_warnings(kamata_load)
kamata_sanitize(kamata_load)
