# The career record and the game's save codec (K8 C1a): pure data and functions over core alone. `ui`, `host` and tests may include it, `sim` never. Same float rules as the other pure layers.
add_library(kamata_career STATIC codec.cpp new_record.cpp record_initialiser.cpp
  rules/awards.cpp rules/distance.cpp rules/history.cpp rules/points_to_unlock.cpp rules/colour.cpp rules/options.cpp rules/mode_gate.cpp rules/password.cpp rules/trial_rank.cpp rules/typed_name.cpp rules/recorded_start.cpp rules/time_attack_rank.cpp rules/rival_courses.cpp rules/gp_class_clear.cpp rules/challenge_win.cpp)
target_include_directories(kamata_career PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_career PUBLIC kamata_core)
kamata_sim_target(kamata_career)
kamata_warnings(kamata_career)
kamata_sanitize(kamata_career)
