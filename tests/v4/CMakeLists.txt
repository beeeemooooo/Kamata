# V4: what the renderer is shown. The view contract (src/view): the interpolation, the hash and the types' guards, disc-free.
kamata_add_test(view_unit kamata_view_tests SOURCES view_test.cpp LIBS kamata_core kamata_view)

# The sparks of a burst at an age (src/view/effects/spark_age): the launch, the ageing, the life, the purity, disc-free.
kamata_add_test(spark_age_unit kamata_spark_age_tests SOURCES spark_age_test.cpp LIBS kamata_core kamata_view)

# The race camera's stage on hand-worked values (src/sim/camera_*).
kamata_add_test(camera_unit kamata_camera_tests SOURCES camera_test.cpp LIBS kamata_core kamata_sim)

# The adapter from the simulation's records to ViewFacts (src/host/view_adapter, no SDL).
kamata_add_test(view_adapter_unit kamata_view_adapter_tests SOURCES view_adapter_test.cpp LIBS kamata_view_adapter)

# The precondition of the adapter's wheel step, read from the user's disc: every class unit is at most pi. Skipped (77), never passed, without a disc.
add_executable(kamata_view_adapter_disc_tests view_adapter_disc_test.cpp)
target_link_libraries(kamata_view_adapter_disc_tests PRIVATE kamata_core kamata_assets kamata_load)
target_include_directories(kamata_view_adapter_disc_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
kamata_sim_target(kamata_view_adapter_disc_tests)
kamata_warnings(kamata_view_adapter_disc_tests)
kamata_sanitize(kamata_view_adapter_disc_tests)
add_test(NAME view_adapter_disc COMMAND kamata_view_adapter_disc_tests)
set_tests_properties(view_adapter_disc PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)

# V0 for the race camera (K3 plan 3A): the generated camera functions of docs/ledger/camera-ledger.tsv, compiled in place under the V0 execution layer, beside the
# ports, fuzzed. Only in the V0 presets (they set KAMATA_FUKAMI_DIR). Every row of the ledger is compiled (the ported ones and the callees they need to link); the
# registry answers the addresses a function resumes at.
if(KAMATA_FUKAMI_DIR)
  # Every row of the ledger is compiled (the ported ones and the callees they need to link) from Fukami's own output: the oracle's overlay holds only maths, and 2cb4c8's would
  # pull in more of it than mode 4 needs.
  include(${CMAKE_CURRENT_SOURCE_DIR}/generated_library.cmake)
  kamata_v4_generated_library(camera "${CMAKE_SOURCE_DIR}/docs/ledger/camera-ledger.tsv" registerCameraFunctions)
  set(_camera_registry "${_registry}")

  add_executable(camera_v0 camera_v0.cpp camera_v0_stubs.cpp "${_camera_registry}")
  target_include_directories(camera_v0 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(camera_v0 PRIVATE kamata_v0_camera kamata_v0_update_tree kamata_sim kamata_census kamata_core)
  kamata_v0_ee_setup(camera_v0)
  if(MSVC)
    target_link_options(camera_v0 PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME camera_v0 COMMAND camera_v0 --iterations 20000)

  # V0 for the race-start flyover's camera (docs/ledger/intro-ledger.tsv): the point of a keyframe, the node the camera stands at and the camera record of a shot.
  kamata_v4_generated_library(intro "${CMAKE_SOURCE_DIR}/docs/ledger/intro-ledger.tsv" registerIntroFunctions)
  set(_intro_registry "${_registry}")
  add_executable(intro_v0 intro_v0.cpp intro_v0_stubs.cpp "${_intro_registry}")
  target_include_directories(intro_v0 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(intro_v0 PRIVATE kamata_v0_intro kamata_v0_update_tree kamata_sim kamata_census kamata_core)
  kamata_v0_ee_setup(intro_v0)
  if(MSVC)
    target_link_options(intro_v0 PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME intro_v0 COMMAND intro_v0 --iterations 20000)

  # V0 for the demo camera's record step (docs/ledger/demo-ledger.tsv): the range test, the search of a section's entries and one tick of a record.
  kamata_v4_generated_library(demo "${CMAKE_SOURCE_DIR}/docs/ledger/demo-ledger.tsv" registerDemoFunctions)
  set(_demo_registry "${_registry}")
  add_executable(demo_v0 demo_v0.cpp "${_demo_registry}")
  target_include_directories(demo_v0 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(demo_v0 PRIVATE kamata_v0_demo kamata_v0_update_tree kamata_sim kamata_census kamata_core)
  kamata_v0_ee_setup(demo_v0)
  if(MSVC)
    target_link_options(demo_v0 PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME demo_v0 COMMAND demo_v0 --iterations 20000)
endif()

# The race camera in lockstep with the oracle's stock-settings trace (docs/behaviour/view.md 9): the camera set from the oracle's end of tick, one step, compared at the next.
# Skipped (77), never passed, without the trace or the disc. The trace is the oracle's run of rrv-oracle/scripts/oracle_view_runs.sh with RANGES=view-ranges-cam.txt.
set(KAMATA_K6_ORACLE_OUT "$ENV{KAMATA_ORACLE_ROOT}/local/oracle-out" CACHE PATH "The oracle's output folder with the K6 recordings (k6-<tag>/ticks.kotk)")
set(KAMATA_CAMERA_TRACE "$ENV{KAMATA_ORACLE_ROOT}/local/oracle-out/cam-race/ticks.kotk" CACHE FILEPATH "The oracle's delta trace of the owner's race at stock settings, with the camera's ranges")
if(DEFINED ENV{KAMATA_DISC_FOLDER} AND NOT "$ENV{KAMATA_DISC_FOLDER}" STREQUAL "")
  set(_camera_disc "$ENV{KAMATA_DISC_FOLDER}")
else()
  set(_camera_disc "")
endif()
add_executable(camera_lockstep camera_lockstep.cpp)
target_include_directories(camera_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../v1)
target_link_libraries(camera_lockstep PRIVATE kamata_oracle_import kamata_core kamata_sim kamata_assets kamata_load)
kamata_sim_target(camera_lockstep)
kamata_warnings(camera_lockstep)
kamata_sanitize(camera_lockstep)
add_test(NAME camera_lockstep COMMAND camera_lockstep "${KAMATA_CAMERA_TRACE}" "${_camera_disc}")
set_tests_properties(camera_lockstep PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)
# The same over the two-player recordings (K6 M2, docs/behaviour/view.md 10): from the countdown on the oracle's camera block and listener record are the SECOND view's (the original has one block, which view 1 overwrites), so the lockstep
# compares view 1 (the car `allCars[1]`, the second pad's two bytes, focal length 397.5) bit for bit; the first view's camera is the same function over car 0.
foreach(_tag two two-cw)
  add_test(NAME camera_lockstep_k6_${_tag} COMMAND camera_lockstep "${KAMATA_K6_ORACLE_OUT}/k6-${_tag}/ticks.kotk" "${_camera_disc}")
  set_tests_properties(camera_lockstep_k6_${_tag} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)
endforeach()
# The race camera's modes 1 to 3 over k6-camview (K6 M3d): 5400 ticks of the r4 race, the mode word 0 -> 1 (the game's own view button, tick 3250), 0 (button, 3550), 1, 3, 2, 4, 0 (the oracle's pokes, written at the end of
# the tick before each stretch: README.txt of the recording). --first-tick 3115 is the first race tick. The stack word the chase filter adds is the one the trace shows (0x01DBEF90, an untraced stack word of 0x200518's frame).
# Mode 4 (ticks 4750 to 5049: the poke 4749:1DC0B14:4) is not ported (its heading is the library's double arctangent, which the oracle runs as the host's atan2): --skip-mode 4 leaves those 300 ticks out, counted in the output and required (--expect-skipped 300: the run fails unless exactly 300 were skipped, so a mode word that moved cannot hide ticks). --stale-lane makes the run check that the word the oracle's
# fourth lane implies is exactly the one fed in every chase tick whose filter step ran, and it prints which words (three) would differ in how many of the 600 chase ticks with the simulation's own 0 (D1128).
add_test(NAME camera_lockstep_k6_camview COMMAND camera_lockstep "${KAMATA_K6_ORACLE_OUT}/k6-camview/ticks.kotk" "${_camera_disc}" --first-tick 3115 --stale-lane 01DBEF90 --skip-mode 4 --expect-skipped 300
         --poke 3849:1DC0B14:1 --poke 3849:1DC0B1C:1 --poke 4149:1DC0B14:3 --poke 4449:1DC0B14:2 --poke 4749:1DC0B14:4 --poke 5049:1DC0B14:0)
set_tests_properties(camera_lockstep_k6_camview PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)
# The flyover's shake (playtest 5, F6) over k6-shake: the owner's race on course group 4 night (the course whose flyover plays a shaking shot) with the flyover not skipped (r4-noskip.txt), the C library's rand record and the shake's
# smoothed pair in the ranges (`py -I tools/study/k6/k6_mode_runs.py run shake`). All 721 flyover ticks are compared bit for bit; --expect-shake 124 makes the run fail unless exactly 124 of them played the shaking shot, so a
# trace that never reaches it cannot pass. The draws the engines' sound makes from the same stream come before the shake's two in 11 of those ticks; the run finds the place the pose says and prints it.
add_test(NAME camera_lockstep_k6_shake COMMAND camera_lockstep "${KAMATA_K6_ORACLE_OUT}/k6-shake/ticks.kotk" "${_camera_disc}" --expect-shake 124)
set_tests_properties(camera_lockstep_k6_shake PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)

# The demo camera in lockstep with the oracle's trace of the first demo race (docs/behaviour/demo-camera.md 6): its records and the camera block set from the end of tick t - 1, one step over the end of
# tick t's cars, hub and pad, compared at the end of t. Skipped (77), never passed, without the trace or the disc. The trace is `fs-demo-stock` (the full-state ranges at stock settings).
set(KAMATA_DEMO_TRACE "$ENV{KAMATA_ORACLE_ROOT}/local/oracle-out/fs-demo-stock/ticks.kotk" CACHE FILEPATH "The oracle's stock-settings trace of the first demo race with the full-state ranges")
add_executable(demo_camera_lockstep demo_camera_lockstep.cpp)
target_include_directories(demo_camera_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../v1)
target_link_libraries(demo_camera_lockstep PRIVATE kamata_oracle_import kamata_core kamata_sim kamata_assets kamata_load)
kamata_sim_target(demo_camera_lockstep)
kamata_warnings(demo_camera_lockstep)
kamata_sanitize(demo_camera_lockstep)
add_test(NAME demo_camera_lockstep COMMAND demo_camera_lockstep "${KAMATA_DEMO_TRACE}" "${_camera_disc}" --listener)
set_tests_properties(demo_camera_lockstep PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS disc)
# The same stage over the replay of `k6-replay-cam` (K6 M3b, M3d; docs/behaviour/demo-camera.md 6): the replay's ticks 4262 to 4499 show the course's recorded shots (views 0 and 1; the view button's presses at 4330 and
# 4500 move it on), 4500 to 4669 is the free view 2 (the car's own view turned by the pad: M3d), 4670 to 4839 the free view 3 (the track view: M3d; its state words 0x334A94 .. 0x334AA0 and 0x333B60 are
# compared too) and 4840 to 5350 the shots again: the whole replay in one run. The shake is in no shot played here (the stage would refuse it): not provable by lockstep (register row D1117).
add_test(NAME demo_camera_lockstep_k6_replay_cam COMMAND demo_camera_lockstep "${KAMATA_K6_ORACLE_OUT}/k6-replay-cam/ticks.kotk" "${_camera_disc}" --first-tick 4262 --last-tick 5350 --listener)
set_tests_properties(demo_camera_lockstep_k6_replay_cam PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)
# Playtest 4, 1 (D1955 (e)): the replay's listener (`0x2169E0(0, 0)`'s silent branch after the replay camera, `sim::shotListenerPose` / `carListenerPose`) against the oracle's table at 0x1E37370 over the handler ticks of `k6-replay-gp-snd`
# (the owner's GP, the results' REPLAY at 4260, the recording limit poked so that it fades out by its own rule; the run whose sound trace streams.md 9 is measured on: every tick a recorded shot). The replay with the view
# button's presses (`k6-replay-cam`, above: 170 of its ticks in a free view, the first place's branch) and the demo's run check it with --listener too.
add_test(NAME demo_camera_lockstep_k6_replay_gp_listener COMMAND demo_camera_lockstep "${KAMATA_K6_ORACLE_OUT}/k6-replay-gp-snd/ticks.kotk" "${_camera_disc}" --first-tick 4262 --last-tick 5255 --listener)
set_tests_properties(demo_camera_lockstep_k6_replay_gp_listener PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)

# The opening cinematic's machine and camera in lockstep with the oracle's trace of the attract loop from the cold boot to record 3530 (docs/behaviour/cinematic.md 3.2, 5): the screen over the disc's plan, its words and the camera's
# compared with the cinematic's words at the end of each tick. Skipped (77), never passed, without the trace or the disc. The trace is `c1-cine` (rrv-oracle, commit 1f917fa9, ranges in docs/behaviour/cinematic.md 5).
set(KAMATA_CINEMATIC_TRACE "$ENV{KAMATA_ORACLE_ROOT}/local/oracle-out/c1-cine/ticks.kotk" CACHE FILEPATH "The oracle's trace of the attract loop with the cinematic's words")
add_executable(cinematic_camera_lockstep cinematic_camera_lockstep.cpp)
target_include_directories(cinematic_camera_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tools/kamatatool)
target_link_libraries(cinematic_camera_lockstep PRIVATE kamata_oracle_import kamata_core kamata_assets kamata_load kamata_ui_cinematic kamata_host_cinematic)
kamata_sim_target(cinematic_camera_lockstep)
kamata_warnings(cinematic_camera_lockstep)
kamata_sanitize(cinematic_camera_lockstep)
add_test(NAME cinematic_camera_lockstep COMMAND cinematic_camera_lockstep "${KAMATA_CINEMATIC_TRACE}" "${_camera_disc}")
set_tests_properties(cinematic_camera_lockstep PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)

# The draw selection in lockstep with the oracle's stock-settings traces (docs/behaviour/draw-select.md): the visible block list and every car's particle permission, from the
# oracle's memory at the end of each tick, the course's lists from the disc. Skipped (77), never passed, without the traces or the disc. The traces are runs of
# rrv-oracle/scripts/oracle_view_runs.sh at stock settings with the view blocks, the hub and the cars in their ranges (`fs-race-stock`).
set(KAMATA_SELECT_RACE_TRACE "$ENV{KAMATA_ORACLE_ROOT}/local/oracle-out/fs-race-stock/ticks.kotk" CACHE FILEPATH "The oracle's stock-settings trace of the owner's race with the view blocks and the cars")
add_executable(select_lockstep select_lockstep.cpp)
target_include_directories(select_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(select_lockstep PRIVATE kamata_oracle_import kamata_core kamata_sim kamata_assets kamata_load)
kamata_sim_target(select_lockstep)
kamata_warnings(select_lockstep)
kamata_sanitize(select_lockstep)
add_test(NAME select_lockstep_race COMMAND select_lockstep "${KAMATA_SELECT_RACE_TRACE}" "${_camera_disc}")
set_tests_properties(select_lockstep_race PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS disc)
# The selection of the two-player race's second view (K6 M2): the oracle's selection words at the end of the tick are view 1's pass (the other player first, layout 3, the split screen's fog) and the permission words are both views'.
foreach(_tag two two-cw)
  add_test(NAME select_lockstep_k6_${_tag} COMMAND select_lockstep "${KAMATA_K6_ORACLE_OUT}/k6-${_tag}/ticks.kotk" "${_camera_disc}")
  set_tests_properties(select_lockstep_k6_${_tag} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS disc)
endforeach()

# The projection, the draw record's matrix and the cars' cull and level of detail in lockstep with the oracle's trace and Fukami's scene capture (docs/behaviour/draw-select.md 6). The
# table of the capture's CarDraw records is made by tools/census/draw/car_draw_table.py (`py -I car_draw_table.py <scene.rrvsc> local/s4ref/cardraw.tsv`). Skipped (77), never passed, without
# the trace, the disc or the table.
set(KAMATA_CARDRAW_TABLE "${CMAKE_SOURCE_DIR}/local/s4ref/cardraw.tsv" CACHE FILEPATH "The table of the scene capture's CarDraw records")
add_executable(cull_lockstep cull_lockstep.cpp)
target_include_directories(cull_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cull_lockstep PRIVATE kamata_oracle_import kamata_core kamata_sim kamata_assets kamata_load)
kamata_sim_target(cull_lockstep)
kamata_warnings(cull_lockstep)
kamata_sanitize(cull_lockstep)
add_test(NAME cull_lockstep_race COMMAND cull_lockstep "${KAMATA_SELECT_RACE_TRACE}" "${_camera_disc}" "${KAMATA_CARDRAW_TABLE}")
set_tests_properties(cull_lockstep_race PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS disc)

# V0 for the draw selection (docs/ledger/select-ledger.tsv): the generated selection functions under the V0 execution layer, beside the ports, fuzzed. Only in the V0 presets.
if(KAMATA_FUKAMI_DIR)
  kamata_v4_generated_library(select "${CMAKE_SOURCE_DIR}/docs/ledger/select-ledger.tsv" registerSelectFunctions)
  add_executable(select_v0 select_v0.cpp "${_registry}")
  target_include_directories(select_v0 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests)
  target_link_libraries(select_v0 PRIVATE kamata_v0_select kamata_v0_update_tree kamata_sim kamata_census kamata_core kamata_assets kamata_load)
  kamata_v0_ee_setup(select_v0)
  if(MSVC)
    target_link_options(select_v0 PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME select_v0 COMMAND select_v0 --iterations 20000)

  add_executable(cull_v0 cull_v0.cpp "${_registry}")
  target_include_directories(cull_v0 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(cull_v0 PRIVATE kamata_v0_select kamata_v0_update_tree kamata_sim kamata_census kamata_core)
  kamata_v0_ee_setup(cull_v0)
  if(MSVC)
    target_link_options(cull_v0 PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME cull_v0 COMMAND cull_v0 --iterations 20000)
endif()

# The draw selection's stages on hand-worked values (src/sim/draw_select*).
kamata_add_test(select_unit kamata_select_tests SOURCES select_test.cpp LIBS kamata_core kamata_sim)

# The cars a picture wider than 4:3 shows past the window's sides (D77): the cull's side-hidden record, the facts' test and the renderer's widening, on made-up boxes.
kamata_add_test(wide_cull_unit kamata_wide_cull_tests SOURCES wide_cull_test.cpp LIBS kamata_core kamata_sim kamata_view)

# The draw data loader over a made lift and executable (src/load/draw_data_load).
kamata_add_test(draw_data_load_unit kamata_draw_data_load_tests SOURCES draw_data_load_test.cpp LIBS kamata_core kamata_assets kamata_load)
target_include_directories(kamata_draw_data_load_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)




# The fog data loader over a made executable (src/load/fog_data_load).
kamata_add_test(fog_data_load_unit kamata_fog_data_load_tests SOURCES fog_data_load_test.cpp LIBS kamata_core kamata_assets kamata_load)
target_include_directories(kamata_fog_data_load_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)

# The reflection facts: the modes' loader over a made executable and the row search, fade and offsets (src/load/reflection_data_load, src/sim/draw_select_reflection).
kamata_add_test(reflection_data_unit kamata_reflection_data_tests SOURCES reflection_data_test.cpp LIBS kamata_core kamata_assets kamata_load kamata_sim)
target_include_directories(kamata_reflection_data_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)

# The light data loader over a made file and executable (src/load/light_data_load).
kamata_add_test(light_data_load_unit kamata_light_data_load_tests SOURCES light_data_load_test.cpp LIBS kamata_core kamata_assets kamata_load)
target_include_directories(kamata_light_data_load_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)

# V7 over the user's disc: the command stream's hash of every frame is equal across two runs and 1 and N threads (kamatatool gate-v7). Skipped (77), never passed, without a disc.
add_test(NAME v7_stream_stable COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:kamatatool> -DTICKS=900 -P ${CMAKE_CURRENT_SOURCE_DIR}/stream_stability.cmake)
set_tests_properties(v7_stream_stable PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc PROCESSORS 8)

# V4 (K3 plan 3A): the ViewFacts of every tick of the owner's race from the oracle's state against the facts the oracle's own words make (facts_lockstep.cpp). It loads the whole state
# from the trace's image (tests/v1/sim_image.h), so it is built only in the V0 presets, like the V1 tools. Needs the trace, the race's replay (`v1_replay_from_tree` makes it from the
# recording; not stored) and a disc; skipped (77), never passed, without them.
if(KAMATA_FUKAMI_DIR)
  set(KAMATA_V4_REPLAY "${CMAKE_SOURCE_DIR}/local/rp/v3/owner.krpl" CACHE FILEPATH "The owner's race as a replay file, for the V4 facts lockstep")
  add_executable(v4_facts_lockstep facts_lockstep.cpp)
  target_include_directories(v4_facts_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests/v1)
  target_link_libraries(v4_facts_lockstep PRIVATE kamata_oracle_import kamata_host_replay kamata_view_adapter kamata_load kamata_assets kamata_sim kamata_core)
  kamata_sim_target(v4_facts_lockstep)
  kamata_warnings(v4_facts_lockstep)
  kamata_v0_ee_setup(v4_facts_lockstep)
  set(KAMATA_HUD_RACE_TRACE "$ENV{KAMATA_ORACLE_ROOT}/local/oracle-out/hud-race-stock/ticks.kotk" CACHE FILEPATH "The oracle's stock-settings trace of the owner's race holding only the HUD's records (0x335020, 0x100000..0x102000)")
  add_test(NAME v4_facts_lockstep_race COMMAND v4_facts_lockstep "${KAMATA_SELECT_RACE_TRACE}" "${KAMATA_V4_REPLAY}" --hud-trace "${KAMATA_HUD_RACE_TRACE}")
  set_tests_properties(v4_facts_lockstep_race PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 LABELS disc)

  # The cars' light trails (K3b B3d) against the oracle's bank, tick by tick, over r4's stock trace (the tunnel holds the trails; trails_lockstep.cpp).
  set(KAMATA_TRAILS_R4_TRACE "$ENV{KAMATA_ORACLE_ROOT}/local/oracle-out/fs-r4-stock/ticks.kotk" CACHE FILEPATH "The oracle's stock-settings trace of r4 (the cars, the camera, the trails' bank)")
  set(KAMATA_V4_R4_REPLAY "${CMAKE_SOURCE_DIR}/local/rp/v3/r4.krpl" CACHE FILEPATH "r4 as a replay file, for the light trails' lockstep")
  add_executable(v4_trails_lockstep trails_lockstep.cpp)
  target_include_directories(v4_trails_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests/v1)
  target_link_libraries(v4_trails_lockstep PRIVATE kamata_oracle_import kamata_host_replay kamata_load kamata_assets kamata_sim kamata_core)
  kamata_sim_target(v4_trails_lockstep)
  kamata_warnings(v4_trails_lockstep)
  kamata_v0_ee_setup(v4_trails_lockstep)
  add_test(NAME v4_trails_lockstep_r4 COMMAND v4_trails_lockstep "${KAMATA_TRAILS_R4_TRACE}" "${KAMATA_V4_R4_REPLAY}" --first-tick 2513)
  set_tests_properties(v4_trails_lockstep_r4 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 LABELS disc)
endif()

# The cinematic's effects against the oracle's effects capture (docs/behaviour/cinematic.md 4.4, 5.2): the C library's rand stream (the state at each tick's effects and the total, 270,312 draws) and the particle system of shots
# 13 and 36 (the emitters' bytes and floats at each tick). Skipped (77), never passed, without the capture or the disc. The capture is `cine-fx3` (rrv-oracle-cine, commit with the flare hook; run in docs/behaviour/cinematic.md 5.2).
set(KAMATA_CINEMATIC_FX "$ENV{KAMATA_ORACLE_CINE_ROOT}/local/oracle-out/cine-fx3/fx.bin" CACHE FILEPATH "The oracle's effects capture of the opening cinematic")
add_executable(cinematic_fx_lockstep cinematic_fx_lockstep.cpp)
target_include_directories(cinematic_fx_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tools/kamatatool)
target_link_libraries(cinematic_fx_lockstep PRIVATE kamata_core kamata_assets kamata_load kamata_host_cinematic kamata_ui_cinematic)
kamata_sim_target(cinematic_fx_lockstep)
kamata_warnings(cinematic_fx_lockstep)
kamata_sanitize(cinematic_fx_lockstep)
add_test(NAME cinematic_fx_lockstep COMMAND cinematic_fx_lockstep "${KAMATA_CINEMATIC_FX}" "${_camera_disc}")
set_tests_properties(cinematic_fx_lockstep PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)

# The five cards' draw arguments against the oracle's packet lists (kind 12 of a capture of the same run with the card hooks; docs/behaviour/cinematic.md 4.6).
set(KAMATA_CINEMATIC_CARDS "$ENV{KAMATA_ORACLE_CINE_ROOT}/local/oracle-out/cine-cards/fx.bin" CACHE FILEPATH "The oracle's capture of the opening cinematic's cards")
add_executable(cinematic_cards_lockstep cinematic_cards_lockstep.cpp)
target_link_libraries(cinematic_cards_lockstep PRIVATE kamata_core kamata_assets kamata_load kamata_host_cinematic kamata_ui_cinematic)
kamata_sim_target(cinematic_cards_lockstep)
kamata_warnings(cinematic_cards_lockstep)
kamata_sanitize(cinematic_cards_lockstep)
add_test(NAME cinematic_cards_lockstep COMMAND cinematic_cards_lockstep "${KAMATA_CINEMATIC_CARDS}" "${_camera_disc}")
set_tests_properties(cinematic_cards_lockstep PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)

# The wheels' frames against the original's draw record in the oracle's trace of the owner's race (docs/status/k3-wheels.md). Skipped (77), never passed, without the trace or the
# disc: it reads the trace the draw selection's lockstep reads (KAMATA_SELECT_RACE_TRACE), through the same `trace_reads.h` as `cull_lockstep` (D102). It also composes the frontend's wheel frames.
add_executable(wheel_lockstep wheel_lockstep.cpp)
target_include_directories(wheel_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wheel_lockstep PRIVATE kamata_oracle_import kamata_core kamata_sim kamata_assets kamata_load kamata_render_frontend)
kamata_sim_target(wheel_lockstep)
kamata_warnings(wheel_lockstep)
kamata_sanitize(wheel_lockstep)
add_test(NAME wheel_lockstep_race COMMAND wheel_lockstep "${KAMATA_SELECT_RACE_TRACE}" "${_camera_disc}")
set_tests_properties(wheel_lockstep_race PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS disc)
