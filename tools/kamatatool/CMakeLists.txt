# kamatatool: the command-line tools of plan 7.3, one executable with subcommands.
add_executable(kamatatool
  main.cpp commands.cpp expectations.cpp file_io.cpp survey_options.cpp commands/save_dump_command.cpp
  commands/maths_fingerprint_command.cpp commands/replay_info_command.cpp commands/oracle_replay_command.cpp
  commands/disc_survey_command.cpp commands/disc_compare_command.cpp commands/course_survey_command.cpp commands/camera_path_survey_command.cpp commands/sound_survey_command.cpp commands/sound_script.cpp commands/sound_render_command.cpp commands/sound_race_render_command.cpp commands/sound_compare_command.cpp commands/audio_compare.cpp commands/oracle_sound_command.cpp commands/oracle_voices_command.cpp
  commands/geometry_survey_command.cpp commands/geometry_oracle_command.cpp commands/course_assets_survey_command.cpp commands/animated_props_command.cpp commands/trail_command.cpp commands/scenery_facts_command.cpp
  commands/frame_source.cpp commands/frame_census_command.cpp commands/frame_facts.cpp commands/frame_hash_command.cpp commands/frame_draw_command.cpp commands/rt_size_command.cpp commands/frame_hud.cpp commands/hud_art_command.cpp commands/reflection_art_command.cpp commands/smoke_art_command.cpp commands/course_card_command.cpp commands/menu_art_command.cpp commands/menu_trace_draw.cpp commands/menu_mode_picture_command.cpp commands/results_shot_command.cpp commands/logo_art_command.cpp commands/logo_draw_command.cpp commands/logo_run_command.cpp commands/title_run_command.cpp commands/title_draw_command.cpp commands/demo_draw_command.cpp commands/shot_options.cpp commands/perf_command.cpp commands/presentmon_command.cpp commands/presentmon_merge.cpp
  commands/rt_split_command.cpp commands/gate_v7_command.cpp commands/loading_draw_command.cpp commands/cinematic_survey_command.cpp commands/cinematic_run_command.cpp commands/cinematic_cards_command.cpp commands/cinematic_character_command.cpp commands/pack_sections_command.cpp commands/cinematic_draw_command.cpp commands/cinematic_frame_command.cpp commands/character_loader.cpp commands/character_soup_hash_command.cpp commands/character_skin_check_command.cpp commands/materials_command.cpp commands/materials_keys.cpp commands/materials_sheets.cpp commands/materials_table.cpp commands/materials_road.cpp commands/settings_check_command.cpp commands/settings_font_check.cpp commands/settings_mock_page.cpp)
target_include_directories(kamatatool PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kamatatool PRIVATE kamata_core kamata_host_career kamata_assets kamata_audio kamata_ui kamata_ui_title kamata_ui_loading kamata_ui_cinematic kamata_host_cinematic kamata_host_cinematic_scene kamata_host_cinematic_pictures kamata_host_loading kamata_host_demo_plan kamata_oracle_import kamata_trail_lib kamata_render_frontend kamata_render_hud kamata_render_hud_pass kamata_render_logo_pass kamata_render_screen_pass kamata_host_title kamata_render_post kamata_tool_frame_submit kamata_render_execute kamata_render_raytrace kamata_render_frame kamata_render_frame_log kamata_load kamata_host_race kamata_render_menu_support kamata_ui_pc_settings)
# The frame commands build frames whose facts and streams are some 190 KB each (`frame-hash` holds two facts, a stream and the history); an unoptimised or sanitised build's larger frames overflowed the default 1 MB
# (msvc-release without optimisation and msvc-asan, 2026-11-21): the same 16 MB as `kamata`.
if(KAMATA_RHI_BACKEND STREQUAL "Metal")   # `frame-draw --gpu-bench`: the GPU time of a frame from the command buffer, through the Metal test hooks (a developer tool; the program that ships is not linked with them)
  target_sources(kamatatool PRIVATE commands/frame_metal_bench.cpp)
  target_link_libraries(kamatatool PRIVATE kamata_rhi_test_hooks)
  target_compile_definitions(kamatatool PRIVATE KAMATA_RHI_METAL=1)
endif()
kamata_large_stack(kamatatool)
kamata_sim_target(kamatatool)
kamata_warnings(kamatatool)
kamata_sanitize(kamatatool)
