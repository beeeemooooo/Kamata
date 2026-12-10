# The renderer's frontend: a pure function from the view's facts to a plain-data command stream (K3 plan 3.4). It links no graphics API
# (the executor, a second target, records the stream to the RHI) and is built under the simulation's float rules so that the stream's hash
# is the same on both compilers (V7).
add_library(kamata_render_frontend STATIC
  layer2d.cpp course_card_trail.cpp material.cpp scene_hash.cpp scene_textures.cpp scene_animation.cpp texture_crop.cpp scene_course.cpp scene_cars.cpp prepare_scene.cpp detail/scene_builder.cpp detail/part_meshes.cpp scene_props.cpp scene_scenery.cpp
  material_signals.cpp rt_course_normals.cpp rt_lighting.cpp rt_probe_set.cpp material_table.cpp material_labels.cpp rt_geometry.cpp texture_filtering.cpp rt_instances.cpp rt_occluder.cpp rt_shadows.cpp rt_lights.cpp command_stream.cpp projection.cpp course_draws.cpp car_draws.cpp scenery_draws.cpp prop_draws.cpp detail/car_environment.cpp detail/window_reflection.cpp build_frame.cpp detail/scene_effects.cpp detail/scene_character.cpp character_geometry.cpp detail/scene_menu_floor.cpp detail/smoke_draws.cpp detail/spark_draws.cpp detail/trail_draws.cpp detail/lamp_draws.cpp detail/glow_lamp.cpp detail/car_glow_draws.cpp detail/scenery_lamp_draws.cpp lamp_tables.cpp depth_of_field.cpp colour_grade.cpp detail/dof_bands.cpp logo_draw.cpp logo_build.cpp logo_model.cpp screen_draw.cpp screen_sprite.cpp title_build.cpp title_pictures.cpp loading_build.cpp loading_pictures.cpp cinematic_layer.cpp cinematic_effects_layer.cpp cinematic_card_draw.cpp)
target_include_directories(kamata_render_frontend PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_render_frontend PUBLIC kamata_core kamata_view kamata_assets)
kamata_sim_target(kamata_render_frontend)
kamata_warnings(kamata_render_frontend)
kamata_sanitize(kamata_render_frontend)
