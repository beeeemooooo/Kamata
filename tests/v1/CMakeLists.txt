# V1: the update tree in per-tick lockstep with the oracle (plan 7.3; skill kamata-v0-harness). Built with the V0
# reference only: it needs Fukami's generated functions, compiled by tests/v0 under Kamata's execution layer.
if(KAMATA_FUKAMI_DIR)
  # The registry answers computed calls (jalr, jr). Fukami's register_functions.cpp names every address a call can reach
  # and the generated function that runs there (an address in the middle of a function maps to that function); the
  # registry takes the lines whose function is in the ledger.
  set(_registry "${CMAKE_CURRENT_BINARY_DIR}/tree_registry.cpp")
  file(STRINGS "${KAMATA_FUKAMI_DIR}/generated/rr5/output/register_functions.cpp" _lines
       REGEX "registerFunction\\(0x[0-9a-f]+, sub_[0-9A-F]+_0x[0-9a-f]+\\)")
  set(_decls "")
  set(_regs "")
  set(_declared "")
  foreach(line IN LISTS _lines)
    string(REGEX MATCH "registerFunction\\(0x([0-9a-f]+), (sub_[0-9A-F]+_0x([0-9a-f]+))\\)" _m "${line}")
    set(_alias "${CMAKE_MATCH_1}")
    set(_function "${CMAKE_MATCH_2}")
    if("${_function}.cpp" IN_LIST KAMATA_TREE_FILES)
      if(NOT _function IN_LIST _declared)
        string(APPEND _decls "void ${_function}(std::uint8_t*, R5900Context*, PS2Runtime*);\n")
        list(APPEND _declared "${_function}")
      endif()
      string(APPEND _regs "  runtime.registerFunction(0x${_alias}u, &${_function});\n")
    endif()
  endforeach()
  file(CONFIGURE OUTPUT "${_registry}" CONTENT
"// Generated at configure time from register_functions.cpp and docs/ledger/port-ledger.tsv. Do not edit.
#include <cstdint>
#include \"ps2_runtime.h\"
#include \"tree_machine.h\"

@_decls@
namespace kamata::v1 {
void registerTree(PS2Runtime& runtime) {
@_regs@}
}  // namespace kamata::v1
" @ONLY)


  # The ported functions: one thunk per file in thunks/ (thunk_<address>.cpp). A thunk binds a port to the generated
  # calling convention. Two uses: V0 runs it beside the generated function (v0_ports), V1 puts it in the tree in place of
  # the generated function through an alias with the generated function's name. The generated object is then never linked:
  # the alias object comes first, and a static library member is pulled only to resolve a symbol nobody defined.
  file(GLOB _thunk_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/thunks/thunk_*.cpp")
  list(SORT _thunk_files)
  # Bisecting a lockstep failure: thunks listed here (hex addresses, separated by plus signs) are left out of the tree, so the generated function
  # runs there. Empty in every committed configuration.
  set(KAMATA_V1_EXCLUDE_THUNKS "" CACHE STRING "Thunk addresses (hex, separated by plus signs) to leave out of V1 while bisecting")
  string(REPLACE "+" ";" _excluded_thunks "${KAMATA_V1_EXCLUDE_THUNKS}")
  foreach(excluded IN LISTS _excluded_thunks)
    list(FILTER _thunk_files EXCLUDE REGEX "thunk_${excluded}\\.cpp$")
  endforeach()
  set(_alias "${CMAKE_CURRENT_BINARY_DIR}/tree_aliases.cpp")
  set(_table "${CMAKE_CURRENT_BINARY_DIR}/ports_table.cpp")
  set(_alias_decls "")
  set(_alias_defs "")
  set(_table_decls "")
  set(_table_rows "")
  foreach(file IN LISTS _thunk_files)
    string(REGEX MATCH "thunk_([0-9a-f]+)\.cpp$" _m "${file}")
    set(_a "${CMAKE_MATCH_1}")
    kamata_tree_symbol(_name "${_a}")
    string(APPEND _alias_decls "namespace kamata::v1 { void thunk_${_a}(Call&); }\n")
    string(APPEND _alias_defs
"void ${_name}(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) {
  PS_LOG_ENTRY(\"${_name}\");
  kamata::v1::Call call(rdram, ctx, runtime, 0x${_a}u);
  kamata::v1::thunk_${_a}(call);
  call.finish();
}
")
    string(APPEND _table_decls "void ${_name}(std::uint8_t*, R5900Context*, PS2Runtime*);\nnamespace kamata::v1 { void thunk_${_a}(Call&); }\n")
    string(APPEND _table_rows "    {0x${_a}u, \"${_name}\", &${_name}, &kamata::v1::thunk_${_a}},\n")
  endforeach()
  list(LENGTH _thunk_files _thunk_count)
  file(CONFIGURE OUTPUT "${_alias}" CONTENT
"// Generated at configure time from tests/v1/thunks. Do not edit.
#include <cstdint>
#include \"ps2_log.h\"
#include \"ps2_runtime.h\"
#include \"thunk.h\"

@_alias_decls@
@_alias_defs@" @ONLY)
  file(CONFIGURE OUTPUT "${_table}" CONTENT
"// Generated at configure time from tests/v1/thunks. Do not edit.
#include <cstdint>
#include \"ps2_runtime.h\"
#include \"ports_table.h\"

@_table_decls@
namespace kamata::v1 {
const PortEntry kPorts[] = {
@_table_rows@};
const unsigned kPortCount = @_thunk_count@;
}  // namespace kamata::v1
" @ONLY)

  add_library(kamata_v1_thunks STATIC ${_thunk_files})
  target_include_directories(kamata_v1_thunks PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(kamata_v1_thunks PUBLIC kamata_core)
  kamata_v0_ee_setup(kamata_v1_thunks)
  kamata_warnings(kamata_v1_thunks)

  # The sources every V1/V0 test executable used to compile for itself (about 11 s a copy of tree_machine.cpp and of the registry, in 22 executables), compiled once. They are OBJECT
  # libraries taken as `$<TARGET_OBJECTS:...>` among each executable's sources, never linked as a library: the objects then stand exactly where the sources stood on the link line
  # (before the alias object and before the static libraries), so the substitution of D16 (docs/ARCHITECTURE.md) is unchanged: tree_aliases.cpp stays a direct object of each
  # executable, the registry and the machine only reference the generated functions, and the static library kamata_v0_update_tree supplies a generated function only where no
  # alias defines it. A STATIC library here would pull its members only on demand and could change which definition is found. The usage requirements come from the same libraries the
  # executables linked.
  add_library(kamata_v1_tree OBJECT tree_machine.cpp "${_registry}")
  target_include_directories(kamata_v1_tree PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(kamata_v1_tree PRIVATE kamata_v0_update_tree kamata_oracle_import kamata_core)
  kamata_v0_ee_setup(kamata_v1_tree)
  add_library(kamata_v1_image_compare OBJECT image_compare.cpp)
  target_include_directories(kamata_v1_image_compare PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(kamata_v1_image_compare PRIVATE kamata_core)
  kamata_v0_ee_setup(kamata_v1_image_compare)
  # The sound replays shared by the V4 comparisons of the flush, the cars and the chain.
  add_library(kamata_v4_car_sound_objects OBJECT ../v4/car_sound_entry_step.cpp ../v4/sound_tables_for_trace.cpp)
  target_include_directories(kamata_v4_car_sound_objects PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/..)
  target_link_libraries(kamata_v4_car_sound_objects PRIVATE kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
  kamata_v0_ee_setup(kamata_v4_car_sound_objects)
  add_library(kamata_v4_flush_replay_objects OBJECT ../v4/sound_flush_replay.cpp)
  target_include_directories(kamata_v4_flush_replay_objects PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/..)
  target_link_libraries(kamata_v4_flush_replay_objects PRIVATE kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
  kamata_v0_ee_setup(kamata_v4_flush_replay_objects)

  # The V0 cases (shape and fixup of each port), one file per subject.
  file(GLOB _v0_case_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/v0_cases/v0_case_*.cpp")
  list(SORT _v0_case_files)
  add_executable(v0_ports v0_ports.cpp ${_v0_case_files} $<TARGET_OBJECTS:kamata_v1_tree> "${_table}")
  target_include_directories(v0_ports PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v0_ports PRIVATE kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_core)
  kamata_v0_ee_setup(v0_ports)
  if(MSVC)
    target_link_options(v0_ports PRIVATE /INCREMENTAL:NO)
  endif()
  # One process ran every port (204 s): eight shards run in parallel under ctest. The shard of a port is its index in the table modulo 8; the seeds do not depend on the shard, so the
  # union of the shards runs the cases of the single run; the shard 0 also runs the check that the harness can fail; a shard that selects no port fails (v0_ports.cpp).
  set(KAMATA_V0_PORTS_SHARDS 8)
  math(EXPR _last_shard "${KAMATA_V0_PORTS_SHARDS} - 1")
  foreach(_shard RANGE ${_last_shard})
    add_test(NAME v0_ports_${_shard} COMMAND v0_ports --iterations 2000 --shard ${_shard}/${KAMATA_V0_PORTS_SHARDS})
  endforeach()

  # The designed default race run from the disc by the host's session, hashed by the state's fields (layout_hash.h) and not its bytes: the number does not move when a record's layout
  # does (K3 G slice 3; replaces `host_race_default_disc`, which stored the byte-layout hash and moved with every change of SimState). Needs the disc: skipped without one.
  add_executable(host_race_layout_test ${CMAKE_SOURCE_DIR}/tests/host_race_layout_test.cpp)
  target_include_directories(host_race_layout_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests)
  target_link_libraries(host_race_layout_test PRIVATE kamata_host_race kamata_core)
  kamata_v0_ee_setup(host_race_layout_test)
  if(MSVC)
    target_link_options(host_race_layout_test PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME host_race_layout COMMAND host_race_layout_test --expect 87483aaf5a7f2441)
  set_tests_properties(host_race_layout PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180 LABELS disc PROCESSORS 8)

  # The field maps of the records of src/sim against guest memory (tests/v1/thunks/*_map.h; simstate.md 5.2).
  add_executable(v1_records_test records_test.cpp)
  target_include_directories(v1_records_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests)
  target_link_libraries(v1_records_test PRIVATE kamata_core)
  kamata_v0_ee_setup(v1_records_test)
  if(MSVC)
    target_link_options(v1_records_test PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME v1_records COMMAND v1_records_test)

  add_executable(v1_tree_lockstep v1_tree_lockstep.cpp $<TARGET_OBJECTS:kamata_v1_tree> $<TARGET_OBJECTS:kamata_v1_image_compare> "${_alias}")
  target_include_directories(v1_tree_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_tree_lockstep PRIVATE kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_core)
  kamata_v0_ee_setup(v1_tree_lockstep)
  if(MSVC)
    target_link_options(v1_tree_lockstep PRIVATE /INCREMENTAL:NO)
  endif()

  # The same lockstep over the generated functions alone: the reference. Its differences from the oracle (the writes of other
  # guest threads and of the dispatcher between the segments of a call) are the residual that a run with ports must repeat.
  add_executable(v1_tree_generated v1_tree_lockstep.cpp $<TARGET_OBJECTS:kamata_v1_tree> $<TARGET_OBJECTS:kamata_v1_image_compare>)
  target_include_directories(v1_tree_generated PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_tree_generated PRIVATE kamata_v0_update_tree kamata_oracle_import kamata_core)
  kamata_v0_ee_setup(v1_tree_generated)
  if(MSVC)
    target_link_options(v1_tree_generated PRIVATE /INCREMENTAL:NO)
  endif()

  # The second mode: a tick of the root stage over SimState from the oracle's entry state against its exit state (sim_lockstep.cpp; simstate.md 8.6).
  add_executable(v1_sim_lockstep sim_lockstep.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
  target_include_directories(v1_sim_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_sim_lockstep PRIVATE kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_sim kamata_core)
  kamata_v0_ee_setup(v1_sim_lockstep)
  if(MSVC)
    target_link_options(v1_sim_lockstep PRIVATE /INCREMENTAL:NO)
  endif()

  # The K1 gate's whole-race run: every call of the recordings of a race (gate_lockstep.cpp), by hand over the files in local/oracle-out (BASELINES.md).
  add_executable(v1_gate_lockstep gate_lockstep.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
  target_include_directories(v1_gate_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_gate_lockstep PRIVATE kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_sim kamata_core)
  kamata_v0_ee_setup(v1_gate_lockstep)
  if(MSVC)
    target_link_options(v1_gate_lockstep PRIVATE /INCREMENTAL:NO)
  endif()

  # The K1 gate's free run (free_run.cpp): `sim::step` over a whole race with its own state, the replay hash, Inf and NaN, the step time.
  add_executable(v1_free_run free_run.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
  target_include_directories(v1_free_run PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/..)
  target_link_libraries(v1_free_run PRIVATE kamata_host_replay kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
  kamata_v0_ee_setup(v1_free_run)
  if(MSVC)
    target_link_options(v1_free_run PRIVATE /INCREMENTAL:NO)
  endif()

  # The race's rules (K3 S2): 0x215578, 0x2161F8, 0x212118 and 0x216188 over the exit state of a call, against the entry state of the next (rules_lockstep.cpp).
  add_executable(v1_rules_lockstep rules_lockstep.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
  target_include_directories(v1_rules_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_rules_lockstep PRIVATE kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_sim kamata_core)
  kamata_v0_ee_setup(v1_rules_lockstep)
  if(MSVC)
    target_link_options(v1_rules_lockstep PRIVATE /INCREMENTAL:NO)
  endif()

  # The HUD driver against its generated original on a fuzzed image (v0_hud_driver.cpp); the image is the first call of a window of the owner's race.
  add_executable(v0_hud_driver v0_hud_driver.cpp $<TARGET_OBJECTS:kamata_v1_tree>)
  target_include_directories(v0_hud_driver PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v0_hud_driver PRIVATE kamata_v0_hud kamata_v0_update_tree kamata_oracle_import kamata_sim kamata_core)
  kamata_v0_ee_setup(v0_hud_driver)
  if(MSVC)
    target_link_options(v0_hud_driver PRIVATE /INCREMENTAL:NO)
  endif()

  # A section done against its generated original on a fuzzed image (v0_section_done.cpp); the image is the first call of a window of a recording (by hand, like the HUD driver's).
  add_executable(v0_section_done v0_section_done.cpp $<TARGET_OBJECTS:kamata_v1_tree>)
  target_include_directories(v0_section_done PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v0_section_done PRIVATE kamata_v0_section kamata_v0_update_tree kamata_oracle_import kamata_sim kamata_core)
  kamata_v0_ee_setup(v0_section_done)
  if(MSVC)
    target_link_options(v0_section_done PRIVATE /INCREMENTAL:NO)
  endif()

  # The sound flush against its generated original on a fuzzed image (v0_sound_flush.cpp); the image is the first call of a window of the owner's race.
  add_executable(v0_sound_flush v0_sound_flush.cpp $<TARGET_OBJECTS:kamata_v1_tree> $<TARGET_OBJECTS:kamata_v4_sound_batch_events>)
  target_include_directories(v0_sound_flush PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/..)
  target_link_libraries(v0_sound_flush PRIVATE kamata_v0_sound kamata_v0_update_tree kamata_oracle_import kamata_sim kamata_core)
  kamata_v0_ee_setup(v0_sound_flush)
  if(MSVC)
    target_link_options(v0_sound_flush PRIVATE /INCREMENTAL:NO)
  endif()

  # V4 for the flush: the port's flush from the memory the oracle captured at each entry of 0x294F08, against the batches of the trace (tests/v4/v4_sound_flush.cpp). The state
  # loader of this directory needs the execution layer's headers, so it is built here and not with the translator's own test. Skipped (77) without the trace.
  add_executable(v4_sound_flush ../v4/v4_sound_flush.cpp $<TARGET_OBJECTS:kamata_v4_flush_replay_objects> $<TARGET_OBJECTS:kamata_v4_sound_batch_events>)
  target_include_directories(v4_sound_flush PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/..)
  target_link_libraries(v4_sound_flush PRIVATE kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
  kamata_v0_ee_setup(v4_sound_flush)
  if(MSVC)
    target_link_options(v4_sound_flush PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME v4_sound_flush_r4 COMMAND v4_sound_flush ${KAMATA_ORACLE_SOUND_R4})
  set_tests_properties(v4_sound_flush_r4 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS oracle-data)

  # V4 for the cars' sound: the port's `stepCarSoundTick` from the memory the oracle captured at each entry of 0x29F990, against what the game wrote before its call of the flush
  # (tests/v4/v4_sound_cars.cpp). Needs the trace and the disc (KAMATA_DISC_FOLDER, KAMATA_V4_CARS); skipped (77) without them.
  add_executable(v4_sound_cars ../v4/v4_sound_cars.cpp ../v4/sound_cars_replay.cpp $<TARGET_OBJECTS:kamata_v4_car_sound_objects>)
  target_include_directories(v4_sound_cars PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/..)
  target_link_libraries(v4_sound_cars PRIVATE kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
  kamata_v0_ee_setup(v4_sound_cars)
  if(MSVC)
    target_link_options(v4_sound_cars PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME v4_sound_cars_r4 COMMAND v4_sound_cars ${KAMATA_ORACLE_SOUND_R4})
  set_tests_properties(v4_sound_cars_r4 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 LABELS "oracle-data;disc")

  # V4 for the chain: the port's cars' sound from each entry of 0x29F990, its output put over the flush entry's memory, the port's flush, against the next batch (tests/v4/v4_sound_chain.cpp).
  # Needs the trace and the disc; skipped (77) without them.
  add_executable(v4_sound_chain ../v4/v4_sound_chain.cpp ../v4/sound_chain_replay.cpp $<TARGET_OBJECTS:kamata_v4_car_sound_objects> $<TARGET_OBJECTS:kamata_v4_flush_replay_objects> $<TARGET_OBJECTS:kamata_v4_sound_batch_events>)
  target_include_directories(v4_sound_chain PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/..)
  target_link_libraries(v4_sound_chain PRIVATE kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
  kamata_v0_ee_setup(v4_sound_chain)
  if(MSVC)
    target_link_options(v4_sound_chain PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME v4_sound_chain_r4 COMMAND v4_sound_chain ${KAMATA_ORACLE_SOUND_R4})
  set_tests_properties(v4_sound_chain_r4 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 1200 LABELS "oracle-data;disc")

  # V4 for the streamed slots: the callbacks the sound trace records between two calls of the tree, applied by the port to the memory the tree snapshots hold at one exit, against the next entry
  # (tests/v4/v4_sound_streams.cpp). Skipped (77) without the trace or the windows.
  add_executable(v4_sound_streams ../v4/v4_sound_streams.cpp)
  target_include_directories(v4_sound_streams PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/..)
  target_link_libraries(v4_sound_streams PRIVATE kamata_oracle_import kamata_sim kamata_core)
  kamata_v0_ee_setup(v4_sound_streams)
  if(MSVC)
    target_link_options(v4_sound_streams PRIVATE /INCREMENTAL:NO)
  endif()
  kamata_oracle_tree_files(_stream_files full-r4-2512 full-r4-3512 full-r4-4512 full-r4-5512)
  add_test(NAME v4_sound_streams_r4 COMMAND v4_sound_streams ${KAMATA_ORACLE_SOUND_R4} ${_stream_files})
  set_tests_properties(v4_sound_streams_r4 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS oracle-data)

  # The streamed slots' callbacks and channel functions against their generated originals on a fuzzed image (v0_sound_streams.cpp); the image is the first call of a window of the owner's race.
  add_executable(v0_sound_streams v0_sound_streams.cpp $<TARGET_OBJECTS:kamata_v1_tree>)
  target_include_directories(v0_sound_streams PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/..)
  target_link_libraries(v0_sound_streams PRIVATE kamata_v0_streams kamata_v0_update_tree kamata_oracle_import kamata_sim kamata_core)
  kamata_v0_ee_setup(v0_sound_streams)
  if(MSVC)
    target_link_options(v0_sound_streams PRIVATE /INCREMENTAL:NO)
  endif()

  # The particles' ageing against its generated original on a fuzzed pool (v0_particle_ageing.cpp); the image is the first call of a window of the owner's race.
  add_executable(v0_particle_ageing v0_particle_ageing.cpp $<TARGET_OBJECTS:kamata_v1_tree>)
  target_include_directories(v0_particle_ageing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v0_particle_ageing PRIVATE kamata_v0_particles kamata_v0_update_tree kamata_oracle_import kamata_sim kamata_core)
  kamata_v0_ee_setup(v0_particle_ageing)
  if(MSVC)
    target_link_options(v0_particle_ageing PRIVATE /INCREMENTAL:NO)
  endif()

  # The tachometer pointer's angle against the generated 0x251E78 on a fuzzed image (v0_hud_needle.cpp).
  add_executable(v0_hud_needle v0_hud_needle.cpp $<TARGET_OBJECTS:kamata_v1_tree>)
  target_include_directories(v0_hud_needle PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v0_hud_needle PRIVATE kamata_v0_hud kamata_v0_update_tree kamata_oracle_import kamata_render_hud kamata_assets kamata_core)
  kamata_v0_ee_setup(v0_hud_needle)
  if(MSVC)
    target_link_options(v0_hud_needle PRIVATE /INCREMENTAL:NO)
  endif()

  # The palette-sweep gauges' sprite and reference against the generated 0x251E78 on a fuzzed image (v0_hud_sweep.cpp).
  add_executable(v0_hud_sweep v0_hud_sweep.cpp $<TARGET_OBJECTS:kamata_v1_tree>)
  target_include_directories(v0_hud_sweep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v0_hud_sweep PRIVATE kamata_v0_hud kamata_v0_update_tree kamata_oracle_import kamata_assets kamata_core)
  kamata_v0_ee_setup(v0_hud_sweep)
  if(MSVC)
    target_link_options(v0_hud_sweep PRIVATE /INCREMENTAL:NO)
  endif()

  # The race HUD's layout against the generated 0x2538F0 and 0x2524E0 on a fuzzed image (v0_hud_layout.cpp).
  add_executable(v0_hud_layout v0_hud_layout.cpp $<TARGET_OBJECTS:kamata_v1_tree>)
  target_include_directories(v0_hud_layout PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v0_hud_layout PRIVATE kamata_v0_hud kamata_v0_update_tree kamata_oracle_import kamata_render_hud kamata_view kamata_assets kamata_core)
  kamata_v0_ee_setup(v0_hud_layout)
  if(MSVC)
    target_link_options(v0_hud_layout PRIVATE /INCREMENTAL:NO)
  endif()

  # A replay file from a recording of the tree (replay_from_tree.cpp); `kamata --race --headless` runs it from the disc alone (no oracle file read).
  add_executable(v1_replay_from_tree replay_from_tree.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
  target_include_directories(v1_replay_from_tree PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_replay_from_tree PRIVATE kamata_host_replay kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
  kamata_v0_ee_setup(v1_replay_from_tree)
  if(MSVC)
    target_link_options(v1_replay_from_tree PRIVATE /INCREMENTAL:NO)
  endif()
  # K6 M0: V1 from the oracle's state tick by tick over a full-state trace (trace_lockstep.cpp), and a replay file from such a trace (replay_from_trace.cpp). By hand over the files
  # in rrv-oracle/local/oracle-out/k6-<tag> (ticks.kotk and tree.kotr: `k6_mode_runs.py base TAG`).
  foreach(_tool trace_lockstep replay_from_trace)
    add_executable(v1_${_tool} ${_tool}.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
    target_include_directories(v1_${_tool} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(v1_${_tool} PRIVATE kamata_host_replay kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
    kamata_v0_ee_setup(v1_${_tool})
    if(MSVC)
      target_link_options(v1_${_tool} PRIVATE /INCREMENTAL:NO)
    endif()
  endforeach()
  # K6 M4: the HUD's facts from the oracle's state over a K6 recording against the oracle's own HUD records (hud_trace_lockstep.cpp; the second trace `k6-<tag>-hud/ticks.kotk` is made by
  # `tools/study/k6/k6_mode_runs.py hud TAG`).
  add_executable(v1_hud_trace_lockstep hud_trace_lockstep.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
  target_include_directories(v1_hud_trace_lockstep PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_hud_trace_lockstep PRIVATE kamata_view_adapter kamata_host_replay kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
  kamata_v0_ee_setup(v1_hud_trace_lockstep)
  if(MSVC)
    target_link_options(v1_hud_trace_lockstep PRIVATE /INCREMENTAL:NO)
  endif()
  # The oracle's tree snapshot read for the events of one tick (tree_events.cpp): it reads the file and nothing else, so it links the importer only.
  add_executable(v1_tree_events tree_events.cpp)
  target_include_directories(v1_tree_events PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_tree_events PRIVATE kamata_oracle_import kamata_core)
  # The first divergence of the race run from the disc against the oracle's stock trace (trace_compare.cpp; by hand over the files in rrv-oracle/local/oracle-out).
  add_executable(v1_trace_compare trace_compare.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
  target_include_directories(v1_trace_compare PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_trace_compare PRIVATE kamata_host_replay kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
  kamata_v0_ee_setup(v1_trace_compare)
  if(MSVC)
    target_link_options(v1_trace_compare PRIVATE /INCREMENTAL:NO)
  endif()

  # The binders of the functions the whole races do not enter, against the original's code on the machine (binder_diff.cpp).
  add_executable(v1_binder_diff binder_diff.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
  target_include_directories(v1_binder_diff PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_binder_diff PRIVATE kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_sim kamata_core)
  kamata_v0_ee_setup(v1_binder_diff)
  if(MSVC)
    target_link_options(v1_binder_diff PRIVATE /INCREMENTAL:NO)
  endif()

  # The stored snapshots are build products of the oracle (local, large): without them the test is skipped, not passed.
  # Each window: the generated tree writes its residual, then the tree with ports must show the same one.
  kamata_oracle_tree_files(_default_tree_files tree-r2b-2900 tree-r2b-3999 tree-r2b-6200 tree-r2b-9000 tree-r2b-12000 tree-r2b-15500 tree-attract-4650 tree-attract-9000 tree-attract-20000)
  set(KAMATA_V1_TREE_FILES "${_default_tree_files}" CACHE STRING "Oracle tree snapshots (docs/formats/ORACLE_TREE.md) for v1_tree_lockstep; the windows of KAMATA_ORACLE_DIR by default")
  # One test per window (v1_tree_lockstep_<recording>), so that ctest runs the nine in parallel; each runs the generated tree and then the tree with ports on its own file.
  foreach(_file IN LISTS KAMATA_V1_TREE_FILES)
    get_filename_component(_dir "${_file}" DIRECTORY)
    get_filename_component(_window "${_dir}" NAME)
    add_test(NAME v1_tree_lockstep_${_window}
      COMMAND ${CMAKE_COMMAND} -DGENERATED=$<TARGET_FILE:v1_tree_generated> -DPORTED=$<TARGET_FILE:v1_tree_lockstep>
              "-DFILES=${_file}" -DWORK=${CMAKE_CURRENT_BINARY_DIR}/lockstep_tmp_${_window}
              -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_lockstep.cmake)
    set_tests_properties(v1_tree_lockstep_${_window} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  endforeach()

  # The loader of SimState (sim_image.h; simstate.md 5.1 and 5.2) over the same snapshots: the round trip image -> state -> image is the identity.
  add_executable(v1_sim_image_check sim_image_check.cpp)
  target_include_directories(v1_sim_image_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_sim_image_check PRIVATE kamata_oracle_import kamata_core)
  kamata_v0_ee_setup(v1_sim_image_check)
  if(MSVC)
    target_link_options(v1_sim_image_check PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME v1_sim_image
    COMMAND ${CMAKE_COMMAND} -DCHECKER=$<TARGET_FILE:v1_sim_image_check> "-DFILES=${KAMATA_V1_TREE_FILES}" -DTICKS=6
            -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_each_file.cmake)
  set_tests_properties(v1_sim_image PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
  add_test(NAME v1_sim_lockstep
    COMMAND ${CMAKE_COMMAND} -DCHECKER=$<TARGET_FILE:v1_sim_lockstep> "-DFILES=${KAMATA_V1_TREE_FILES}" -DTICKS=40
            -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_each_file.cmake)
  set_tests_properties(v1_sim_lockstep PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  # The sparks' bursts (D450, D451): every call of r4's four recordings (71 bursts), each burst event put into the oracle's slot table of the call's entry and compared with its exit table.
  kamata_oracle_tree_files(_default_spark_files full-r4-2512 full-r4-3512 full-r4-4512 full-r4-5512)
  set(KAMATA_V1_SPARK_FILES "${_default_spark_files}" CACHE STRING "Oracle tree snapshots of r4 whole (every call), for the sparks' bursts against the oracle's slot table")
  # One test per recording (v1_sim_lockstep_sparks_<recording>), run in parallel.
  foreach(_file IN LISTS KAMATA_V1_SPARK_FILES)
    get_filename_component(_dir "${_file}" DIRECTORY)
    get_filename_component(_recording "${_dir}" NAME)
    add_test(NAME v1_sim_lockstep_sparks_${_recording}
      COMMAND ${CMAKE_COMMAND} -DCHECKER=$<TARGET_FILE:v1_sim_lockstep> "-DFILES=${_file}" -DTICKS=1000
              -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_each_file.cmake)
    set_tests_properties(v1_sim_lockstep_sparks_${_recording} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
  endforeach()

  # The set-up against the game's own result at the first call of the tree of a recording (setup_first_tick.cpp; setup-and-seed.md 9.5).
  add_executable(v1_setup_first_tick setup_first_tick.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
  target_include_directories(v1_setup_first_tick PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_setup_first_tick PRIVATE kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_sim kamata_core)
  kamata_v0_ee_setup(v1_setup_first_tick)
  if(MSVC)
    target_link_options(v1_setup_first_tick PRIVATE /INCREMENTAL:NO)
  endif()
  kamata_oracle_tree_files(_default_first_tick_files full-demo-4602 full-r2b-2884)
  set(KAMATA_V1_FIRST_TICK_FILES "${_default_first_tick_files}"
      CACHE STRING "Oracle tree snapshots that start at the first call of the tree of a race (the demo's 4602, the owner's race 2884) in KAMATA_ORACLE_DIR")
  add_test(NAME v1_setup_first_tick
    COMMAND ${CMAKE_COMMAND} -DCHECKER=$<TARGET_FILE:v1_setup_first_tick> "-DFILES=${KAMATA_V1_FIRST_TICK_FILES}" -DTICKS=1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_each_file.cmake)
  set_tests_properties(v1_setup_first_tick PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # The course tables of the snapshots against the disc's pack (course_check.cpp; docs/formats/COURSE.md 10). The disc is the user's:
  # KAMATA_DISC_FOLDER or KAMATA_DISC_CHD in the environment; without one the checker exits 77 and the test is skipped, never passed.
  add_executable(v1_course_check course_check.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
  target_include_directories(v1_course_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_course_check PRIVATE kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
  kamata_v0_ee_setup(v1_course_check)
  if(MSVC)
    target_link_options(v1_course_check PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME v1_course
    COMMAND ${CMAKE_COMMAND} -DCHECKER=$<TARGET_FILE:v1_course_check> "-DFILES=${KAMATA_V1_FIRST_TICK_FILES}" -DTICKS=1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_each_file.cmake)
  set_tests_properties(v1_course PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)
  # What the loader makes from the executable's file against the snapshot's constants and tables (load_check.cpp; docs/formats/EXECUTABLE.md 5). Needs the disc as above.
  add_executable(v1_load_check load_check.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
  target_include_directories(v1_load_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_load_check PRIVATE kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
  kamata_v0_ee_setup(v1_load_check)
  if(MSVC)
    target_link_options(v1_load_check PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME v1_load
    COMMAND ${CMAKE_COMMAND} -DCHECKER=$<TARGET_FILE:v1_load_check> "-DFILES=${KAMATA_V1_FIRST_TICK_FILES}" -DTICKS=1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_each_file.cmake)
  set_tests_properties(v1_load PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)
  # The same check over the K6 recordings' base images (docs/research/k6-modes.md 7, BASELINES "K6 M0": `k6_mode_runs.py base TAG` makes each `k6-<tag>/tree.kotr`): the loader's data for
  # every mode, direction and time of day against what the oracle's own load left in memory. Skipped, never passed, without the files or the disc.
  kamata_oracle_tree_files(_k6_files k6-gp k6-evening k6-night k6-reverse k6-oval k6-duel k6-battle k6-ta k6-ta-reverse k6-free k6-trial99 k6-trial99-end k6-pacman k6-two k6-two-cw)
  set(KAMATA_V1_K6_FILES "${_k6_files}" CACHE STRING "The K6 recordings' base images (tree.kotr) in KAMATA_ORACLE_DIR")
  add_test(NAME v1_load_k6
    COMMAND ${CMAKE_COMMAND} -DCHECKER=$<TARGET_FILE:v1_load_check> "-DFILES=${KAMATA_V1_K6_FILES}" -DTICKS=1 -DEXTRA=--forced-loads
            -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_each_file.cmake)
  set_tests_properties(v1_load_k6 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600 LABELS disc)
  # The V3 hashes of the same recordings (k6_replay_hashes.txt; BASELINES "K6 M1"): a replay file from each recording and the replay hash `kamata --race --headless` reaches.
  add_test(NAME v1_replay_k6
    COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:v1_replay_from_trace> -DKAMATA=$<TARGET_FILE:kamata> -DORACLE=${KAMATA_ORACLE_DIR}/local/oracle-out
            -DHASHES=${CMAKE_CURRENT_SOURCE_DIR}/k6_replay_hashes.txt -DWORK=${CMAKE_CURRENT_BINARY_DIR}/k6_replay_tmp
            -P ${CMAKE_CURRENT_SOURCE_DIR}/k6_replay_hashes.cmake)
  set_tests_properties(v1_replay_k6 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 LABELS disc)
  # K6 M3a, V3 of the game's replay: a replay file from each replay recording run through the race, the results' REPLAY choice and the playback (replay_playback.cpp), twice, to the stored hash
  # (replay_playback_hashes.txt); the tape equals the pad driver's words and the playback's cars are asserted by the tool.
  add_executable(v1_replay_playback replay_playback.cpp)
  target_include_directories(v1_replay_playback PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_replay_playback PRIVATE kamata_core kamata_sim kamata_load kamata_assets kamata_view kamata_render_frontend kamata_host_replay kamata_host_race)
  kamata_sim_target(v1_replay_playback)
  target_compile_definitions(v1_replay_playback PRIVATE _CRT_SECURE_NO_WARNINGS)
  kamata_warnings(v1_replay_playback)
  add_test(NAME v1_replay_playback_k6
    COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:v1_replay_from_trace> -DPLAYBACK=$<TARGET_FILE:v1_replay_playback> -DORACLE=${KAMATA_ORACLE_DIR}/local/oracle-out
            -DHASHES=${CMAKE_CURRENT_SOURCE_DIR}/replay_playback_hashes.txt -DWORK=${CMAKE_CURRENT_BINARY_DIR}/replay_playback_tmp
            -P ${CMAKE_CURRENT_SOURCE_DIR}/replay_playback.cmake)
  set_tests_properties(v1_replay_playback_k6 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 LABELS disc)
  # V1 from the oracle's state, tick by tick, over the K6 recordings in groups (trace_lockstep.cmake): each recording's counts (exact, denormal only, within the allowance, beyond, refused) and the
  # exact list of its beyond ticks with the reason of each are in trace_lockstep_expected.txt; a tick beyond and not listed fails the test. Skipped (77) without the disc or the group's recordings.
  function(kamata_trace_lockstep_group name)
    add_test(NAME v1_trace_lockstep_${name}
      COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:v1_trace_lockstep> -DORACLE=${KAMATA_ORACLE_DIR}/local/oracle-out
              -DEXPECT=${CMAKE_CURRENT_SOURCE_DIR}/trace_lockstep_expected.txt "-DTAGS=${ARGN}" -P ${CMAKE_CURRENT_SOURCE_DIR}/trace_lockstep.cmake)
    set_tests_properties(v1_trace_lockstep_${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 LABELS disc)
  endfunction()
  kamata_trace_lockstep_group(grand_prix gp evening night reverse)
  kamata_trace_lockstep_group(duel duel battle)
  kamata_trace_lockstep_group(single ta ta-reverse free)
  kamata_trace_lockstep_group(trial trial99 trial99-end pacman)
  kamata_trace_lockstep_group(oval oval)
  # K6 M4: the HUD's facts of every mode's recording against the oracle's HUD records (hud_trace_lockstep.cmake, expectations in hud_trace_lockstep_expected.txt).
  add_test(NAME v1_hud_trace_lockstep_k6
    COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:v1_hud_trace_lockstep> -DORACLE=${KAMATA_ORACLE_DIR}/local/oracle-out
            -DEXPECT=${CMAKE_CURRENT_SOURCE_DIR}/hud_trace_lockstep_expected.txt "-DTAGS=duel;battle;ta;free;trial99;pacman;two" -P ${CMAKE_CURRENT_SOURCE_DIR}/hud_trace_lockstep.cmake)
  set_tests_properties(v1_hud_trace_lockstep_k6 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 LABELS disc)
  kamata_trace_lockstep_group(checkpoint oval-auto trial99-auto)   # K6 M1b: the checkpoint race's sections and time extension (a recording whose tag ends in -auto runs with --autodrive)
  kamata_trace_lockstep_group(two two two-cw)   # the two-player race (K6 M2): the second player's rules, HUD driver and tables
  kamata_trace_lockstep_group(replay replay replay-cam replay-gp)   # K6 M3a: the race, then the game's replay (the tape, the restore and the playback), with --replay
  kamata_trace_lockstep_group(finishes gp-finish ta-finish duel-finish battle-finish oval-finish pacman-finish free-finish reverse-finish two-finish)
  # What the loader makes from the disc against the post-load memory of the oracle's 30 loads (load_dump_check.cpp; docs/research/k2-oracle-dumps.md). Needs the disc as
  # above and KAMATA_ORACLE_LOADS (the oracle's k2-load folder); the snapshot is the base the dumps' pages are laid over. Skipped, never passed, without them.
  add_executable(v1_load_dump_check load_dump_check.cpp $<TARGET_OBJECTS:kamata_v1_tree> "${_alias}")
  target_include_directories(v1_load_dump_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(v1_load_dump_check PRIVATE kamata_v1_thunks kamata_v0_update_tree kamata_oracle_import kamata_load kamata_assets kamata_sim kamata_core)
  kamata_v0_ee_setup(v1_load_dump_check)
  if(MSVC)
    target_link_options(v1_load_dump_check PRIVATE /INCREMENTAL:NO)
  endif()
  kamata_oracle_tree_files(_load_dump_base full-r2b-2884)
  add_test(NAME v1_load_dumps
    COMMAND ${CMAKE_COMMAND} -DCHECKER=$<TARGET_FILE:v1_load_dump_check> "-DFILES=${_load_dump_base}" -DTICKS=1
            -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_each_file.cmake)
  set_tests_properties(v1_load_dumps PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 LABELS disc)
  # The gate's whole-race run, a slice of it: the first calls of the demo and of the owner's race (the whole races are run by hand, BASELINES.md).
  add_test(NAME v1_gate_lockstep
    COMMAND ${CMAKE_COMMAND} -DCHECKER=$<TARGET_FILE:v1_gate_lockstep> "-DFILES=${KAMATA_V1_FIRST_TICK_FILES}" -DTICKS=300
            -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_each_file.cmake)
  set_tests_properties(v1_gate_lockstep PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # The free run of the first calls of the demo and of the owner's race: no refusal, no Inf or NaN outside the oracle's lanes, and a hash (two runs must print the same).
  add_test(NAME v1_free_run
    COMMAND ${CMAKE_COMMAND} -DCHECKER=$<TARGET_FILE:v1_free_run> "-DFILES=${KAMATA_V1_FIRST_TICK_FILES}" -DTICKS=300
            -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_each_file.cmake)
  set_tests_properties(v1_free_run PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
  # The same from the loader's SimData (K2 gate check 2; needs the disc as above): the replay hash of the whole races from it is in BASELINES.md.
  add_test(NAME v1_free_run_disc
    COMMAND ${CMAKE_COMMAND} -DCHECKER=$<TARGET_FILE:v1_free_run> "-DFILES=${KAMATA_V1_FIRST_TICK_FILES}" -DTICKS=300 -DEXTRA=--disc
            -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_each_file.cmake)
  set_tests_properties(v1_free_run_disc PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)
  # The race from a replay file: made from the first calls of each recording, the run from sources fed by the file equals the recording-fed run, and the run from the disc and the file alone completes.
  if(TARGET kamata)
    add_test(NAME v1_race_replay
      COMMAND ${CMAKE_COMMAND} -DCONVERTER=$<TARGET_FILE:v1_replay_from_tree> -DFREE_RUN=$<TARGET_FILE:v1_free_run> -DRUNNER=$<TARGET_FILE:kamata>
              "-DFILES=${KAMATA_V1_FIRST_TICK_FILES}" -DWORK=${CMAKE_CURRENT_BINARY_DIR}/race_replay_tmp
              -P ${CMAKE_CURRENT_SOURCE_DIR}/race_replay.cmake)
    set_tests_properties(v1_race_replay PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS disc)
  endif()
  # The binders of what the races do not enter against the original's functions, from every 100th of the first 500 calls of each first-tick file (the whole races, 211 samples, are run by hand).
  add_test(NAME v1_binder_diff
    COMMAND ${CMAKE_COMMAND} -DCHECKER=$<TARGET_FILE:v1_binder_diff> "-DFILES=${KAMATA_V1_FIRST_TICK_FILES}" -DTICKS=500
            -P ${CMAKE_CURRENT_SOURCE_DIR}/v1_each_file.cmake)
  set_tests_properties(v1_binder_diff PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
endif()
