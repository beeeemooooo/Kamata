# The assets layer: the disc, its files and the archive (plan, section 6). Depends on core only.
include(FetchContent)

# libchdr, from its own upstream and pinned by commit (third_party/PROVENANCE.md). Its own sources bring lzma, miniz (its
# replacement for zlib), zstd and dr_flac; none of them is fetched separately. Its settings are plain variables inside a block, so
# nothing leaks into the other fetched projects (SDL3, Tracy) or into later targets; the policy default makes its option() calls
# honour them (libchdr asks for CMake 3.10, where option() would replace a plain variable).
# libchdr's assembly LZMA decoder (MASM, x64 Windows; elsewhere it falls back to C) reads the owner's CHD 1.6 times faster than the
# plain C one (docs/BASELINES.md).
option(KAMATA_CHDR_LZMA_ASM "libchdr: use its assembly LZMA decoder (needs MASM)" ON)
block()
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  set(BUILD_SHARED_LIBS OFF)
  set(CHDR_WANT_TESTS OFF)
  set(CHDR_FLAC_BACKEND drflac)
  set(WITH_SYSTEM_ZLIB OFF)
  set(WITH_SYSTEM_ZSTD OFF)
  set(WITH_LZMA_ASM ${KAMATA_CHDR_LZMA_ASM})
  FetchContent_Declare(libchdr
    URL https://github.com/rtissera/libchdr/archive/47d794151b2b64f6aba60304e6480f4f5a2bc24b.tar.gz
    URL_HASH SHA256=ee1131e748a2c7d7559b7054540ebe49637433901f92071560df52e369f7c7af
    # Sources are shared between build trees; binaries stay in each build tree.
    SOURCE_DIR ${CMAKE_SOURCE_DIR}/local/deps/libchdr-src
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(libchdr)
endblock()

add_library(kamata_assets STATIC
  camera_path.cpp camera_path_selector.cpp camera_path_survey.cpp logo_file.cpp executable_image.cpp effect_words.cpp logo_words.cpp title_words.cpp demo_words.cpp picture_run.cpp title_art.cpp loading_art.cpp prop_placements.cpp scenery_events.cpp scenery_models.cpp menu_engine.cpp turntable_path.cpp scenery_crop.cpp scenery_pack.cpp render_assets.cpp car_extra_hinges.cpp vs_camera_rows.cpp image_string.cpp inline_label.cpp sprite_sheet.cpp
  archive_survey.cpp chd_sector_reader.cpp course_pack.cpp course_survey.cpp directory_file_system.cpp disc_volume.cpp file_system.cpp game_files.cpp iso9660.cpp
  sound/engine_table.cpp sound/sample_block.cpp sound/sound_bank.cpp sound/sound_sample.cpp sound/sound_survey.cpp sound/sound_table.cpp sound/sound_stream.cpp sound/sound_clip.cpp sound/dj_package.cpp sound/reverb_modes.cpp sound/sound_stream_survey.cpp
  layered_file_system.cpp path.cpp r5_archive.cpp r5_compression.cpp r5_pack.cpp r5_table.cpp release.cpp code_constants.cpp record_initialiser.cpp
  hud/hud_files.cpp hud/hud_sweep.cpp hud/hud_sheets.cpp hud/hud_mesh.cpp hud/hud_message.cpp hud/hud_fade_table.cpp hud/needle_file.cpp hud/map_marker_row.cpp hud/hud_font.cpp hud/hud_sign_panel.cpp hud/hud_art_build.cpp menu/menu_colours.cpp menu/menu_font.cpp menu/menu_art.cpp menu/menu_info_tables.cpp menu/menu_blocks.cpp menu/menu_lattice_art.cpp menu/menu_text.cpp menu/menu_letters.cpp menu/menu_models.cpp menu/menu_mode_picture.cpp menu/packed_picture.cpp menu/menu_intro.cpp menu/menu_intro_tables.cpp menu/ending_pictures.cpp menu/ending_textures.cpp menu/ending_art.cpp menu/ending_cards.cpp menu/menu_tables.cpp menu/menu_race_tables.cpp menu/course_card.cpp menu/menu_figure.cpp
  geometry/car_draw_parts.cpp geometry/car_lod_tables.cpp geometry/car_model.cpp geometry/car_part.cpp geometry/command_stream.cpp geometry/course_geometry.cpp
  geometry/course_props.cpp geometry/course_redraw_texture.cpp geometry/course_texture_coverage.cpp geometry/course_texture_requests.cpp geometry/course_visibility.cpp
  geometry/course_pass.cpp geometry/file_view.cpp geometry/geometry_check.cpp geometry/geometry_file.cpp geometry/geometry_hash.cpp geometry/texture_key_text.cpp
  cinematic_script.cpp cinematic_shots.cpp cinematic_city.cpp cinematic_cameras.cpp cinematic_timeline.cpp cinematic_survey.cpp cinematic_words.cpp cinematic_card_words.cpp cinematic_textures.cpp cinematic_pictures.cpp cinematic_character.cpp lha_decoder.cpp
  geometry/geometry_survey.cpp geometry/material_state.cpp geometry/part_set.cpp geometry/register_writes.cpp geometry/release_geometry.cpp
  texture/car_cache.cpp texture/car_chain_bundle.cpp texture/car_lod_chains.cpp texture/car_lod_rule.cpp texture/car_paint.cpp texture/car_section_stream.cpp texture/car_texture_file.cpp texture/car_texture.cpp texture/car_texture_readback.cpp texture/chain_interpreter.cpp texture/course_chain.cpp texture/course_texture_reader.cpp
  texture/course_textures.cpp texture/course_texture_variants.cpp texture/texture_rect.cpp texture/cpu_texture.cpp texture/gif_stream.cpp texture/gs_address.cpp texture/indexed_readback.cpp
  texture/reflection_sources.cpp texture/chain_file_picture.cpp texture/smoke_pictures.cpp texture/register_texture.cpp texture/gs_image_memory.cpp texture/host_transfer.cpp texture/transfer_log.cpp texture/sprite_fill.cpp texture/texture_digest.cpp
  cinematic_character_shots.cpp cinematic_character_draw.cpp)
target_include_directories(kamata_assets PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kamata_assets PUBLIC kamata_core PRIVATE chdr-static)
kamata_sim_target(kamata_assets)
kamata_warnings(kamata_assets)
kamata_sanitize(kamata_assets)
