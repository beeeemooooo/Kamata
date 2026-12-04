# The disc tests of the assets layer: run kamatatool over the owner's own disc and assert the survey counts, and that the folder
# and the CHD hold the same bytes. Usage: cmake -DTOOL=<kamatatool> -P disc_tests.cmake
# The disc is the user's and is not in the repository: KAMATA_DISC_FOLDER names the extracted files and KAMATA_DISC_CHD the CHD image.
# With neither set the test is skipped (ctest shows it as skipped through SKIP_REGULAR_EXPRESSION), never passed.
# -DPASSES=main (the default; test assets_disc, every preset): every survey once, on the folder when there is a folder (disc-survey on four threads), else on the CHD.
# -DPASSES=equality (test assets_disc_equality, gate only, not registered under ASan): the passes main leaves out, each asserting the same constants: disc-survey of the folder on one
# thread; with a CHD too, disc-survey and six more surveys of the CHD (the course survey, reflection and smoke pictures, camera paths, sound banks, the HUD's files) and disc-compare of the folder
# with the CHD. Skipped with KAMATA_SKIP without a folder.
if(NOT PASSES)
  set(PASSES main)
endif()
if(NOT PASSES STREQUAL "main" AND NOT PASSES STREQUAL "equality")
  message(FATAL_ERROR "PASSES must be main or equality, not ${PASSES}")
endif()
if(NOT TOOL)
  message(FATAL_ERROR "TOOL not set")
endif()
include(${CMAKE_CURRENT_LIST_DIR}/hud_disc_expected.cmake)   # the HUD survey's constants, shared with hud_disc_tests.cmake
set(folder "$ENV{KAMATA_DISC_FOLDER}")
set(chd "$ENV{KAMATA_DISC_CHD}")
if(NOT folder AND NOT chd)
  message("KAMATA_SKIP: set KAMATA_DISC_FOLDER (the extracted disc) and/or KAMATA_DISC_CHD (the CHD image) to run the disc tests")
  return()
endif()
if(PASSES STREQUAL "equality" AND NOT folder)
  message("KAMATA_SKIP: the equality passes need KAMATA_DISC_FOLDER (the one-thread pass and the comparison with the CHD)")
  return()
endif()

# The US release: 1,135 entries, 297 of them compressed, every one located and read. The digest is the hash of the entries'
# hashes in index order (docs/formats/R5_ALL.md, 6): it does not depend on the thread count or on the source.
set(expected --expect entries=1135 --expect located=1135 --expect compressed=297 --expect decoded=297 --expect readable=1135
             --expect digest=47575e0fbfbda368)

# The seven course packs (docs/formats/COURSE.md 8): every pack parsed, the copies in entries 246 to 252 and 1089 to 1095 equal to their sections,
# and the relations of the format counted over all 13,795 nodes. The digest is the hash of the packs' hashes and sizes in group order.
set(course_expected --expect packs=7 --expect parsed=7 --expect tables=7 --expect flags=7 --expect nodes=13795 --expect lengths=13795
                    --expect lengthwords=13795 --expect roadangles=13795 --expect totals=7 --expect startnodes=14 --expect zones=56
                    --expect digest=c6c12ae0dbfdd326)

# The cars' reflection pictures (docs/formats/ENV_MAP.md): the 15 course keys name 8 distinct files of R5.ALL (261 to 268), each played and its three pictures read.
set(reflection_expected --expect keys=15 --expect entries=8 --expect failures=0 --expect digest=9cd1f4e83fc52ab5 --expect mode3keys=10 --expect digest3=bea0203d2d691ec4)

# The smoke's pictures (docs/formats/SMOKE.md): entry 260 played, the mask and the two tint layers read (three pictures of 32 x 32).
set(smoke_expected --expect pictures=3 --expect digest=bbbe185a8ba0a875)

# The camera paths (docs/formats/CAMERA_PATH.md): the selector's 42 words name the 30 files of entries 464 to 493, every file parses (4 sections each), the 30 intros hold 150 shots whose end frames are
# the running totals (720 ticks in 27 intros, 719 in two, 712 in one), the effects records and the point kinds counted. The digest is FNV-1a over each entry's number and bytes.
set(camera_expected --expect entries=30 --expect parsed=30 --expect selector=42 --expect selector_distinct=30 --expect intro_shots=150 --expect intros_of_five=30 --expect end_frames=150
                    --expect length_720=27 --expect length_719=2 --expect length_712=1 --expect length_other=0 --expect demo_shots=1731
                    --expect shot_kind_0=449 --expect shot_kind_1=874 --expect shot_kind_2=142 --expect shot_kind_3=416
                    --expect point_kind_0=43 --expect point_kind_1=10 --expect point_kind_2=529 --expect point_kind_3=16 --expect point_kind_4=2
                    --expect intro_effects=93 --expect intro_dof=91 --expect intro_shakes=2 --expect demo_shakes=3 --expect digest=7fe4ddf5b974eaee)

# The opening cinematic (docs/formats/CINEMATIC.md, docs/behaviour/cinematic.md 1): the script's 94 steps play 36 shots (31 camera, 5 cards) from tick 366 to the End step at 3515; the nine anchors measured on
# the running game and the two totals equal the timeline's; the ten models hold 4,046 blocks and the ten skies 30 records, of one distinct content; the city's node table is group 2's with 1,407 nodes and 35 segments of other values.
set(cinematic_expected --expect script_steps=94 --expect shots=36 --expect camera_shots=31 --expect cards=5 --expect first_tick=366 --expect end_tick=3515 --expect all_track_rows=2539 --expect views=4 --expect shot_tables=31
                       --expect shot_2_start=846 --expect card_0_start=1383 --expect first_car=1503 --expect card_3_first=2551 --expect card_3_last=2630 --expect last_car=3002 --expect shot_37_start=3003
                       --expect shot_38_start=3170 --expect card_4_start=3275 --expect title_start=3516 --expect camera_rows=2529 --expect three_d_ticks=2549
                       --expect city_blocks=4046 --expect city_sky_records=30 --expect city_sky_distinct=1 --expect city_nodes=1411 --expect city_nodes_different=1407 --expect city_segments_different=35
                       --expect city_digest=80a08c724c01126a --expect camera_digest=787aa6ab25e3be2d)

# The opening cinematic's screen over the disc's plan (docs/behaviour/cinematic.md 2): the machine reproduces the timeline's anchors (set-up 6 ticks, the script from 366, End at 3515), 2,529 ticks with the scene and 2,549 with the bars.
set(cinematic_run_expected --expect setup_ticks=6 --expect first_script_tick=366 --expect end_tick=3515 --expect title_start=3516 --expect shot_2_start=846 --expect card_0_start=1383 --expect first_car=1503
                           --expect last_car=3002 --expect card_3_first=2551 --expect card_3_last=2630 --expect shot_37_start=3003 --expect shot_38_start=3170 --expect card_4_start=3275
                           --expect scene_ticks=2529 --expect letterbox_ticks=2549 --expect flash_first=366 --expect flash_last=3184 --expect rand_draws=270312 --expect particles_drawn=20068)

# The cinematic's cards, banner and flare (docs/formats/CINEMATIC.md 6): the five LHA-packed cards decode and parse (5, 6, 5, 6 and 6 pictures), the banner (512 x 56) and the flare (five of 64 x 64); the digest is FNV-1a over every picture's RGBA.
set(cinematic_cards_expected --expect pictures=34 --expect card0_pictures=5 --expect card1_pictures=6 --expect card2_pictures=5 --expect card3_pictures=6 --expect card4_pictures=6 --expect banner_pictures=1 --expect flare_pictures=5
                             --expect card0_sizes=258x38i,384x58i,384x58i,384x58i,32x32i --expect banner_sizes=512x56i --expect flare_sizes=64x64i,64x64i,64x64i,64x64i,64x64i --expect digest=4a8061bc729546b3)

# The cinematic's character (docs/formats/CINEMATIC.md 7; D843: the strips, weights and the 32 vertex-animation sets read too): 44 parts (34 skinned in 64 skin groups holding 9,893 vertices, 10 rigid with 1,318), all 64 bones named, a second part set of 675 vertices, 19 + 19 tracks of the
# character (1,382 frames each) and 14 + 14 of the car rigs (875 frames); the digest is FNV-1a over every part's positions.
set(cinematic_character_expected --expect parts=44 --expect skinned_parts=34 --expect rigid_parts=10 --expect skin_groups=64 --expect skinned_vertices=9893 --expect rigid_vertices=1318 --expect bones_used=64
                                 --expect extra_parts=1 --expect extra_vertices=675 --expect rotation_tracks=19 --expect translation_tracks=19 --expect rotation_frames=1382 --expect translation_frames=1382
                                 --expect car_tracks=14 --expect car_frames=875 --expect digest=d31c6984e9a2fd94
                                 --expect strips=1441 --expect strip_records=21659 --expect batches=172 --expect texcoords=11738 --expect weighted_vertices=9893
                                 --expect vertex_sets=32 --expect vertex_set_parts=216 --expect vertex_set_frames=2215
                                 --expect character_shots=18 --expect shadow_shots=4 --expect later_masks=2 --expect light_tables=18 --expect phase_tables=8 --expect car_shots=10 --expect hidden_words=266 --expect shot_digest=f71ed1126f6ca760)

# The sound banks (docs/formats/SOUND_BANK.md, SOUND_SAMPLE.md): the 180 entries from 909 on all read (90 banks with their samples, 47 tables of sounds, each under the header of the
# entry before it, 43 headers with two tables), 539 samples decoded. The digest is FNV-1a over each entry's number and bytes; the PCM digest over each decoded sample's loop start and
# frames, equal to the independent decode of tools/study/sound_pcm_check.py.
set(sound_expected --expect entries=180 --expect parsed=180 --expect with_samples=90 --expect with_sound_table=47 --expect with_tables=43 --expect tables_read=90 --expect table_records=1268 --expect records_of_other_kind=0
                   --expect records_of_other_attributes=18 --expect tables_longer_than_tones=43 --expect slots_past_count=0
                   --expect programs=810 --expect tones=1130 --expect reverb_tones=936 --expect samples=539 --expect looped_samples=304 --expect frames=26033168
                   --expect digest=cfa5f89eb6c168b4 --expect pcm_digest=1e7e07bd28f6a5b2
                   --expect streams=41 --expect stream_channels=86 --expect stream_frames=527937536 --expect clip_entries=34 --expect clip_packs=2 --expect packed_clips=74
                   --expect clip_frames=12597760 --expect stream_pcm_digest=c621262729205e26)

# The Namco logo (docs/formats/LOGO.md): entry 1132 read, 2,729 points in six groups, the model's 5 parts (82 draw ranges, all textured, 641 vertices, 477 triangles) and the 14 images of its four chains.
set(logo_expected --expect points=2729 --expect group_0=447 --expect group_1=602 --expect group_2=661 --expect group_3=459 --expect group_4=523 --expect group_5=37
                  --expect parts=5 --expect ranges=82 --expect textured_ranges=82 --expect vertices=641 --expect triangles=477 --expect images=14 --expect digest=8f8c33340ed86d5a)

# The logo screen over the real data (docs/behaviour/logo-screen.md 8): the phases' lengths (the game's ticks 32 to 172, 173 to 294, 295 to 356, 357 to 359), the groups' start ticks, the settled dots' extent
# (the oracle's frames: x 210 to 440, y 213 to 243 in the 640 x 448 screen) and the fade's ramp on the oracle's fields (the field is the tick plus 3): the levels are the maxima measured on its frames 299 to 359.
# The title screen over the real executable words (docs/behaviour/title-screen.md 8): the running state from the attract record 3525, the leaving fade from 4425, the end at 4456 with the counter at 932 (the oracle's census of
# the attract loop, 2026-11-11), the demo's exit, and the four sprites' places as the executable's table gives them (the logo 448 x 49 texels at (106, 151), the namco mark, the copyright line, PRESS START).
set(title_run_expected --expect running_from_record=3525 --expect fade_from_record=4425 --expect done_at_record=4456 --expect counter_at_done=932 --expect exit_demo=1 --expect sprites_at_done=4 --expect art_pictures=6 --expect art_indexed=4 --expect art_0_size=312x12 --expect art_1_size=152x19 --expect art_2_size=220x11 --expect art_3_size=448x49 --expect art_4_size=16x16 --expect art_5_size=16x16
                       --expect sprite_0_delay=180 --expect sprite_1_delay=210 --expect sprite_2_delay=240 --expect sprite_3_delay=300
                       --expect sprite_0_x0=106 --expect sprite_0_y0=151 --expect sprite_0_x1=554 --expect sprite_0_y1=200 --expect sprite_0_texels_wide=448 --expect sprite_0_texels_high=49
                       --expect sprite_1_x0=246 --expect sprite_1_y0=326 --expect sprite_1_texels_wide=152 --expect sprite_2_x0=166 --expect sprite_2_y0=354 --expect sprite_2_texels_wide=312
                       --expect sprite_3_x0=209 --expect sprite_3_y0=265 --expect sprite_3_texels_wide=220 --expect sprite_3_texels_high=11)
set(logo_run_expected --expect dots=2729 --expect phase_waiting=5 --expect phase_build_up=141 --expect phase_settled=122 --expect phase_fade_out=62 --expect phase_ending=3
                      --expect load_next_tick=31 --expect done_tick=359 --expect onset_group_2=92 --expect onset_group_1=96 --expect onset_group_3=96 --expect onset_group_0=100 --expect onset_group_4=100 --expect onset_group_5=100
                      --expect max_streaks=2729 --expect dots_x_min=210 --expect dots_x_max=440 --expect dots_y_min=213 --expect dots_y_max=243 --expect letter_x_0=197 --expect letter_x_4=382 --expect letter_y=201
                      --expect fade_level_field_299=255 --expect fade_level_field_300=249 --expect fade_level_field_301=245 --expect fade_level_field_302=241 --expect fade_level_field_310=207
                      --expect fade_level_field_320=165 --expect fade_level_field_330=122 --expect fade_level_field_340=80 --expect fade_level_field_350=38 --expect fade_level_field_357=8
                      --expect fade_level_field_358=4 --expect fade_level_field_359=0)

function(run_tool label)
  execute_process(COMMAND ${TOOL} ${ARGN} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  message("${label}:\n${out}${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${label}: kamatatool ${ARGN} exited ${rc}")
  endif()
endfunction()

if(PASSES STREQUAL "main")
  if(folder)
    run_tool("survey of the folder, four threads" disc-survey ${folder} --threads 4 ${expected})
    set(source ${folder})
  else()
    run_tool("survey of the CHD" disc-survey ${chd} --threads 4 ${expected})
    set(source ${chd})
  endif()
  run_tool("course survey" course-survey ${source} ${course_expected})
  run_tool("reflection pictures" reflection-art ${source} ${reflection_expected})
  run_tool("smoke pictures" smoke-art ${source} ${smoke_expected})
  run_tool("camera paths" camera-path-survey ${source} ${camera_expected})
  run_tool("sound banks" sound-survey ${source} ${sound_expected})
  if(folder)
    # The surveys below are over the extracted folder only (the CHD passes of the equality test cover the shared ones).
    run_tool("opening cinematic of the folder" cinematic-survey ${folder} --threads 4 ${cinematic_expected})
    run_tool("opening cinematic's screen over the folder" cinematic-run ${folder} ${cinematic_run_expected})
    run_tool("opening cinematic's cards, banner and flare of the folder" cinematic-cards ${folder} ${cinematic_cards_expected})
    run_tool("opening cinematic's character of the folder" cinematic-character ${folder} ${cinematic_character_expected})
    run_tool("opening cinematic's character draw facts of the folder" cinematic-draw ${folder} --expect pictures=16 --expect pictures_used=9 --expect picture_digest=9c5d95dc5cda7271 --expect part_digest=c639850797044c7a)
    run_tool("logo file of the folder" logo-art ${folder} ${logo_expected})
    run_tool("logo screen over the folder" logo-run ${folder} ${logo_run_expected})
    run_tool("title screen over the folder" title-run ${folder} ${title_run_expected})
  endif()
else()
  run_tool("survey of the folder, one thread" disc-survey ${folder} --threads 1 ${expected})
  if(chd)
    run_tool("survey of the CHD" disc-survey ${chd} --threads 4 ${expected})
    run_tool("course survey of the CHD" course-survey ${chd} ${course_expected})
    run_tool("reflection pictures of the CHD" reflection-art ${chd} ${reflection_expected})
    run_tool("smoke pictures of the CHD" smoke-art ${chd} ${smoke_expected})
    run_tool("camera paths of the CHD" camera-path-survey ${chd} ${camera_expected})
    run_tool("sound banks of the CHD" sound-survey ${chd} ${sound_expected})
    run_tool("HUD files of the CHD" hud-art ${chd} ${hud_expected})
    # The files the folder holds (R5.STR, the filler of the disc, is not extracted).
    run_tool("folder and CHD hold the same bytes" disc-compare ${folder} ${chd}
             SYSTEM.CNF SLUS_200.02 R5.ALL IOPRP15.IMG MCMAN.IRX MCSERV.IRX PADMAN.IRX RSPU2DRV.IRX SIO2MAN.IRX)
  endif()
endif()
message(STATUS "disc tests (${PASSES}) OK")
