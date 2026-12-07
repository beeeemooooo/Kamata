# Test tiers and areas (owner, 2026-11-13: the whole suite runs once, at the end; everyday runs are selected).
#
# Every test gets exactly one tier label and, when it is heavy, one or more area labels, from the name tables below. The tables are
# the only place the rules live: scripts/select_tests.py reads them from this file (its --selftest checks that it can).
#
#   tier-quick  unit tests over made-up data and the source checks: seconds in total, run on every build.
#   tier-data   needs the disc, the GPU, oracle data or a long run: run when the change can reach its area.
#   tier-gate   only a gate's check needs it (release_check.ps1 -Gate; owner 2026-12-06): equality passes, timing, long gates. A pull request's check leaves it out.
#
# A new test needs no edit here: its name decides. A data or gate test that matches no area rule gets area-any and a
# configure-time warning, so it runs in every "changed" selection until someone adds a rule.
#
# Table format: one quoted string per rule, "<value> <regex>"; the regex is matched against the test name (CMake regex, and the
# subset that Python's re reads the same way: ^ $ | . * [] ()). Comments sit above or beside a rule.

# --- Tier rules --------------------------------------------------------------------------------------------------------------

# A test with one of these labels is never tier-quick: it exits 77 without its data, or needs a device. (A test labelled slow
# or timing is tier-gate, below.)
set(KAMATA_TIER_DATA_LABELS disc gpu oracle-data)

# Labels that make a test tier-gate, whatever else it is.
set(KAMATA_TIER_GATE_LABELS slow timing)

# Names that are tier-gate (checked first).
set(KAMATA_TIER_GATE_RULES
  "gate ^cinematic_gate$"            # the long cinematic run through the host
  "gate _equality$"                  # thread-count and CHD-versus-folder equality passes: compiler-independent, once per pull request
  "gate ^load_time$"                 # timings of the loader
  "gate ^load_whole_time$"
  "gate ^host_load_time$"
  "gate ^host_precise_clock$"
  "gate ^render_reciprocal_sweep_gpu$"   # the skin shader's division over all 2^32 floats on every adapter (20 s release, 200 s ASan): once per pull request, not per change
  # The test review of 2026-11-24 (local/test-review-2026-11-24.md 3.3): long sweeps and in-process careers, not checks of one change.
  "gate ^menu_layer_unit$"           # the layer's invariants over every tick of every menu trace (83 s release, 2,353 s ASan)
  "gate ^host_gp_round_loads$"       # every course a Grand Prix loads, 91 races on the GPU
  "gate ^host_live_smoke$"           # the windowed run on a real adapter (owner, 2026-11-28: not with every change; the gate's full run and a fix to the windowed run, by hand)
  "gate ^host_live_device_loss$"     # the windowed run on a device removed for real (K10 review B2): a windowed run, so with host_live_smoke
  "gate ^host_settings_hold_flow$"   # the settings hold in the menus' race of the flow: over a minute (S1, with host_live_smoke's pins)
  "gate ^host_settings_hold$"        # the settings hold in a race (about 40 s): a windowed run, so with host_live_smoke; run it by hand after a change to the hold
  "gate ^host_fast_boot_determinism$"  # the windowed flow on one thread against host_live_smoke's pin
  "gate ^host_flow_owner_career$"    # the whole flow with the game's menus to round 2, twice
  "gate ^host_flow_second_race$"
  "gate ^assets_menu_disc$"          # the menus' art built four times over the disc
  # Eight of the nine groups of the K6 recordings' lockstep (about 1,440 s in msvc-release-v0); oval (51 s) stays in the data tier as the representative.
  "gate ^v1_trace_lockstep_(grand_prix|duel|single|trial|checkpoint|two|replay|finishes)$"
)

# Names that are tier-data although they carry none of the data labels: heavy, or reading files outside the build tree.
set(KAMATA_TIER_DATA_RULES
  "data ^career_real_saves$"         # reads the owner's saves from files outside the build tree (K8 C1a)
  "data ^v0_"                        # the V0 harness (Fukami's generated code, KAMATA_FUKAMI_DIR only; no check runs it since 2026-12-04: Kamata is standalone)
  "data ^v1_"                        # lockstep and load comparison against the oracle's data
  "data _v0$"
  "data _lockstep"                   # lockstep tests (camera, select, cull, cinematic, facts, trails)
  "data ^v4_"                        # K4 sound and trail tests over oracle data
  "data ^v7_"                        # the render stream tests
  "data ^host_race_layout$"
  "data ^layering_selftest$"         # plants violations in a scratch tree: some seconds of cmake
)

# --- Area rules (first match wins) -------------------------------------------------------------------------------------------
# "<areas, comma separated> <regex>". Areas: area-assets area-load area-sim area-sound area-ui area-render area-rhi area-host
# area-tools.
set(KAMATA_AREA_RULES
  "menu ^menu_|^career_|^v0_career_rules$|^assets_menu_"                        # the game's menus (K8): first, so assets_menu_* is not the assets area
  "assets,sound ^sound_render_"                                # before assets_: reads the sound bank, renders it
  "assets ^assets_|^scenery_disc$"
  "load,sim ^flyover_courses_disc$"
  "load ^load_"
  "sound,host ^host_.*sound"
  "sound ^v4_sound|^v4_cinematic_music"
  "ui,sim ^cinematic_.*lockstep"                               # a lockstep on the simulation's side of the cinematic
  "ui,render,host ^host_character_skin_gpu$|^character_skin_"   # the character's GPU skinning against the CPU's (ui's functions): a change to the shader, its -Gis line or ui/cinematic/character_skin.cpp selects them
  "ui,host ^host_cinematic|^host_attract_timeline|^host_.*flow"
  "ui ^cinematic_|^v0_logo|^v0_title"
  "ui,host ^view_adapter"                                      # src/host/view_adapter: the simulation's state into src/view's frames
  "ui,host ^host_settings_menu_shot$"                          # the settings page's pixel hashes: src/ui/pc_settings draws it, src/host/live puts it over the picture
  "host ^host_"
  "rhi ^rhi_"
  "render ^render_|^v7_"
  "load,sim ^v1_load"                                          # the loader against the oracle's own load (v1_load, v1_load_dumps, v1_load_k6)
  "host,sim ^v1_replay_k6$"                                    # a replay file per K6 recording through kamata --race
  "sim ^v0_|^v1_|_v0$|_lockstep|^v4_"
  "tools ^kamatatool_cli$|^trail_cli$|^perf_cli$|^layering_selftest$"
)

# --- Smoke rules -------------------------------------------------------------------------------------------------------------
# A change in one layer runs every data test of its own area, and of the areas that depend on it only the smoke tests: the one or
# two tests that run the dependent layer end to end over real data. A smoke test gets smoke-<area> for each of its areas. The
# rest of a dependent area's tests check that layer's own logic and wait for the full run.
set(KAMATA_SMOKE_RULES
  "smoke ^assets_disc$"                                        # the whole archive surveyed once
  "smoke ^load_disc$"                                          # every course and race table loaded
  "smoke ^v1_load$|^v1_course$|^v1_race_replay$"               # the loader's output against the oracle, a race replayed (KAMATA_FUKAMI_DIR only; no check sets it since 2026-12-04)
  "smoke ^camera_lockstep$|^select_lockstep_race$"             # the simulation's facts against the oracle's (not under ASan: no-asan; ASan's `changed` runs the host's smoke tests instead)
  "smoke ^v4_sound_readback_r4$"                               # r4's sound through the host's own path
  "smoke ^v7_stream_stable$|^render_execute_gpu$"              # the command stream's hash; a frame on the GPU
  "smoke ^host_attract_timeline$"                              # the flow's screens in order over the disc
  "smoke ^menu_negative_control$"                              # the main menu's machine against the oracle's trace, then its perturbations (the menus' module; W1 main_menu's row has no test of its own)
)

# --- Per-preset exclusions ---------------------------------------------------------------------------------------------------
# msvc-release runs every test once. The second compiler and the sanitiser only add something to the tests whose result they can change, so the rest carry a label that the
# preset's test filter excludes (CMakePresets.json: msvc-asan excludes `timing|no-asan`, clangcl-release `no-clang`; test cleanup 2026-12-04, local/test-review.md 1.3).
# The tier-quick unit tests are in no table: they run in every preset (assets_gs_bulk_unit, 16 to 52 s, is one of them: the review's cut for it is a smaller random count, not an exclusion). A rule here is "<label> <regex>" and the label is the table's own (the first word is kept for the shared format).

# What a memory-error checker cannot see: pictures and shader maths on the GPU, footage, integer surveys of the disc's bytes (the decoders still run under ASan through assets_disc,
# assets_geometry_disc, load_disc and every host test that loads a race), the menus' machines against the oracle's traces (13 menu_*_unit tests, menu_negative_control and the host_game_*
# tests keep them), float hashes of runs that the host race tests run under ASan too, and timings.
set(KAMATA_NO_ASAN_RULES
  "no-asan ^menu_walk_"                                         # one process per walk of the menus' tables
  "no-asan ^menu_scene_control_|^menu_negative_control_"        # the controls of single rows (menu_negative_control, the smoke test, stays)
  "no-asan ^menus_v5$"                                          # the menus' picture against the oracle's frames
  "no-asan ^render_reciprocal_sweep_gpu$"                       # the skin shader's division over every float: adapter maths
  "no-asan ^host_menu_pixel_pins$|^host_rt_(lighting|mips)_shot$|^host_menu_sheen_shot$"   # pixel hashes of the adapter's rasteriser
  "no-asan ^assets_course_assets_disc$|^assets_hud_disc$|^assets_texture_oracle$|^assets_menu_disc$|^scenery_disc$|^flyover_courses_disc$"   # surveys of the disc's bytes
  "no-asan ^load_whole_time$"                                   # a timing of the loader
  "no-asan ^v7_stream_stable$|^v4_sound_.*_r4$|^v4_cinematic_music_r4$"   # hashes of float output
  "no-asan ^host_flow_owner_career$"                            # the whole flow to round 2 with the owner's drive, as host_flow_second_race runs it (125 s under ASan); the owner-career preset and music choice are checked in the release presets
  "no-asan ^(camera|demo_camera|select|wheel)_lockstep"        # the simulation against the oracle's traces: the host race tests run the same code under ASan
)

# ASan at gates only (owner, 2026-12-06: the per-PR check took 20 to 30 minutes, half of it ASan running whole races 8-10x slower). Each of these drives a whole race through the
# host, the same race code host_race_loop runs under ASan in every pull request's check; they keep running in msvc-release and clangcl-release per pull request, and under
# ASan in the gate's check (release_check.ps1 -Gate). Costs are the msvc-asan ones of 2026-12-06.
set(KAMATA_ASAN_GATE_RULES
  "asan-gate ^host_game_results$|^host_dev_win$|^host_player_stage$"                 # 192 s, 174 s, 152 s
  "asan-gate ^host_demo_cycle$|^host_race_modes$|^host_game_pause_race$"             # 136 s, 129 s, 115 s
  "asan-gate ^host_owner_best_lap$|^host_race_volumes$|^host_replay_record$"         # 105 s, 105 s, 82 s
  "asan-gate ^host_shot_smoke$"                                                      # 99 s
)

# What a second compiler cannot change: integer and byte surveys, the passes that only repeat a survey on another thread count or source, the menus' state machines, pixels, windowed
# runs and stage checks without float output of their own. The float hashes (lockstep, v4_*, v7_*, host_split_hash, host_race_*) stay.
set(KAMATA_NO_CLANG_RULES
  "no-clang _equality$"                                         # thread-count and CHD-versus-folder passes
  "no-clang ^menu_walk_|^menu_scene_control_|^menu_negative_control_"
  "no-clang ^menu_layer_unit$"
  "no-clang ^load_whole_time$"
  "no-clang ^assets_(disc|course_assets_disc|hud_disc|geometry_disc|menu_disc)$|^assets_texture_oracle$|^scenery_disc$"   # surveys of the disc's bytes
  "no-clang ^render_reciprocal_sweep_gpu$|^menus_v5$"
  "no-clang ^host_menu_pixel_pins$|^host_rt_(lighting|mips)_shot$|^host_menu_sheen_shot$"
  "no-clang ^host_cinematic_stage$|^host_dev_win$|^host_player_stage$"
)

# The pass runs from the top directory, which does not see this directory's variables: hand the tables over as global properties.
foreach(_table KAMATA_TIER_DATA_LABELS KAMATA_TIER_GATE_LABELS KAMATA_TIER_GATE_RULES KAMATA_TIER_DATA_RULES KAMATA_AREA_RULES KAMATA_SMOKE_RULES KAMATA_NO_ASAN_RULES KAMATA_ASAN_GATE_RULES KAMATA_NO_CLANG_RULES)
  set_property(GLOBAL PROPERTY ${_table} "${${_table}}")
endforeach()

# --- The pass ----------------------------------------------------------------------------------------------------------------

# Every directory under (and including) one, depth first.
function(_kamata_tier_directories dir out)
  set(_all ${dir})
  get_property(_subs DIRECTORY ${dir} PROPERTY SUBDIRECTORIES)
  foreach(_s IN LISTS _subs)
    _kamata_tier_directories(${_s} _more)
    list(APPEND _all ${_more})
  endforeach()
  set(${out} ${_all} PARENT_SCOPE)
endfunction()

# The first word of a rule is its value, the rest its regex (a trailing "#" comment sits outside the quotes).
function(_kamata_rule_match rules name out_value)
  set(${out_value} "" PARENT_SCOPE)
  foreach(_rule IN LISTS rules)
    string(FIND "${_rule}" " " _sp)
    string(SUBSTRING "${_rule}" 0 ${_sp} _value)
    math(EXPR _from "${_sp} + 1")
    string(SUBSTRING "${_rule}" ${_from} -1 _regex)
    if("${name}" MATCHES "${_regex}")
      set(${out_value} "${_value}" PARENT_SCOPE)
      return()
    endif()
  endforeach()
endfunction()

# Runs deferred from the top directory, after every test of every directory exists. Appends labels; keeps the existing ones.
function(kamata_declare_test_tiers)
  foreach(_table KAMATA_TIER_DATA_LABELS KAMATA_TIER_GATE_LABELS KAMATA_TIER_GATE_RULES KAMATA_TIER_DATA_RULES KAMATA_AREA_RULES KAMATA_SMOKE_RULES KAMATA_NO_ASAN_RULES KAMATA_ASAN_GATE_RULES KAMATA_NO_CLANG_RULES)
    get_property(${_table} GLOBAL PROPERTY ${_table})
  endforeach()
  _kamata_tier_directories(${CMAKE_SOURCE_DIR} _dirs)
  foreach(_dir IN LISTS _dirs)
    get_property(_tests DIRECTORY ${_dir} PROPERTY TESTS)
    foreach(_t IN LISTS _tests)
      get_property(_labels TEST ${_t} DIRECTORY ${_dir} PROPERTY LABELS)

      set(_tier tier-quick)
      foreach(_l IN LISTS KAMATA_TIER_DATA_LABELS)
        if(_l IN_LIST _labels)
          set(_tier tier-data)
        endif()
      endforeach()
      _kamata_rule_match("${KAMATA_TIER_DATA_RULES}" ${_t} _hit)
      if(_hit)
        set(_tier tier-data)
      endif()
      foreach(_l IN LISTS KAMATA_TIER_GATE_LABELS)
        if(_l IN_LIST _labels)
          set(_tier tier-gate)
        endif()
      endforeach()
      _kamata_rule_match("${KAMATA_TIER_GATE_RULES}" ${_t} _hit)
      if(_hit)
        set(_tier tier-gate)
      endif()

      set(_add ${_tier})
      if(NOT _tier STREQUAL "tier-quick")
        _kamata_rule_match("${KAMATA_AREA_RULES}" ${_t} _areas)
        if(_areas)
          string(REPLACE "," ";" _areas "${_areas}")
          _kamata_rule_match("${KAMATA_SMOKE_RULES}" ${_t} _smoke)
          foreach(_a IN LISTS _areas)
            list(APPEND _add area-${_a})
            if(_smoke AND _tier STREQUAL "tier-data")
              list(APPEND _add smoke-${_a})
            endif()
          endforeach()
        else()
          list(APPEND _add area-any)
          message(WARNING "Test ${_t} (${_tier}) matches no area rule in tests/TestTiers.cmake: it gets area-any and runs in every selection. Add a rule.")
        endif()
      endif()
      _kamata_rule_match("${KAMATA_NO_ASAN_RULES}" ${_t} _hit)
      if(_hit)
        list(APPEND _add no-asan)
      endif()
      _kamata_rule_match("${KAMATA_ASAN_GATE_RULES}" ${_t} _hit)
      if(_hit)
        list(APPEND _add asan-gate)
      endif()
      _kamata_rule_match("${KAMATA_NO_CLANG_RULES}" ${_t} _hit)
      if(_hit)
        list(APPEND _add no-clang)
      endif()
      set_property(TEST ${_t} DIRECTORY ${_dir} APPEND PROPERTY LABELS ${_add})
    endforeach()
  endforeach()
endfunction()

# The selector's own check: its tables parse out of this file and its made-up change lists give the selections written down in it.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND AND KAMATA_PLAIN_BUILD)   # a script over the source tree: the plain build only (the top CMakeLists.txt)
  add_test(NAME select_tests_selftest
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/scripts/select_tests.py --selftest)
endif()
