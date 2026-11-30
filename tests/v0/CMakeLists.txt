# V0 harness (plan 7.2, 7.3). Bring-up only: nothing here is linked into
# kamata, and nothing here is under src/.

# 1. The harness self-test: needs nothing outside the repository.
kamata_add_test(v0_selftest kamata_v0_selftest SOURCES v0_selftest.cpp INCLUDES ${CMAKE_CURRENT_SOURCE_DIR})

# The execution layer of section 2, tested on its own (no Fukami): every
# operation it defines against hand-worked ISA values.
kamata_add_test(v0_ee_layer kamata_v0_ee_layer_test SOURCES ee_layer_test.cpp ee/ee_stubs.cpp
                INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/ee LIBS kamata_census)
if(MSVC)
  # The test checks constant expressions on purpose (C4127); _mm_blendv_ps is SSE4.1.
  target_compile_options(kamata_v0_ee_layer_test PRIVATE /wd4127)
  if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    target_compile_options(kamata_v0_ee_layer_test PRIVATE /clang:-msse4.1)
  endif()
endif()

# 2. The reference: Fukami's generated functions of the func_2045E8 update
# tree, compiled IN PLACE from the Fukami checkout (read-only; nothing is
# copied into the repository or the build tree), under Kamata's own execution
# layer in tests/v0/ee. That layer defines the macros and runtime types the
# generated sources use; it was written from the instruction set and plan 6.1,
# with names taken from the generated sources, and no Fukami runtime header is
# on any include path. Off unless KAMATA_FUKAMI_DIR is set; the *-v0 presets
# set it. Test tools only: never part of kamata.
set(KAMATA_FUKAMI_DIR "" CACHE PATH "Fukami checkout (rrv-recomp) holding generated/rr5/output; empty = off")
if(KAMATA_FUKAMI_DIR)
  # The tree is the call closure recorded in the port ledger (docs/ledger/port-ledger.tsv, first column). Each function
  # comes from the oracle's overlay when it has a body there (the game's own maths, which Fukami replaces with host code)
  # and from Fukami's committed output otherwise (skill kamata-oracle).
  set(KAMATA_ORACLE_DIR "" CACHE PATH "Oracle checkout (rrv-oracle) holding generated/oracle/overlay; empty = the tree has no maths bodies")
  set(_gen "${KAMATA_FUKAMI_DIR}/generated/rr5/output")
  set(_overlay "${KAMATA_ORACLE_DIR}/generated/oracle/overlay")
  # The first column of every row after the header. The notes hold semicolons, so the file is not read as a list.
  file(READ "${CMAKE_SOURCE_DIR}/docs/ledger/port-ledger.tsv" _ledger_text)
  string(REGEX MATCHALL "\n[0-9a-f]+\t" _ledger_rows "${_ledger_text}")
  set(_tree_files "")
  foreach(row IN LISTS _ledger_rows)
    string(REGEX MATCH "[0-9a-f]+" _addr "${row}")
    kamata_tree_symbol(_symbol "${_addr}")
    list(APPEND _tree_files "${_symbol}.cpp")
  endforeach()
  # The set-up functions that have a port (docs/ledger/setup-ledger.tsv, status v0 or v1) are compiled too, so that V0 can run them beside their ports;
  # they are not in KAMATA_TREE_FILES (the tree machine does not register them). The status is the tenth column.
  file(READ "${CMAKE_SOURCE_DIR}/docs/ledger/setup-ledger.tsv" _setup_text)
  string(REPLACE ";" "," _setup_text "${_setup_text}")  # the notes hold semicolons, which would split a row of the list below
  set(_column "[^\t\n]*\t")
  string(REGEX MATCHALL "\n[0-9a-f]+\t${_column}${_column}${_column}${_column}${_column}${_column}${_column}${_column}v[01]\t" _setup_rows "${_setup_text}")
  set(_setup_files "")
  foreach(row IN LISTS _setup_rows)
    string(REGEX MATCH "[0-9a-f]+" _addr "${row}")
    kamata_tree_symbol(_symbol "${_addr}")
    list(APPEND _setup_files "${_symbol}.cpp")
  endforeach()
  set(_tree_srcs "")
  set(_sha_all "")
  foreach(f IN LISTS _tree_files _setup_files)
    if(KAMATA_ORACLE_DIR AND EXISTS "${_overlay}/${f}")
      set(_path "${_overlay}/${f}")
    elseif(EXISTS "${_gen}/${f}")
      set(_path "${_gen}/${f}")
    else()
      message(FATAL_ERROR "V0: ${f} is in neither ${_overlay} nor ${_gen}")
    endif()
    list(APPEND _tree_srcs "${_path}")
    file(SHA256 "${_path}" _s)
    string(APPEND _sha_all "${_s}")
  endforeach()
  foreach(f ps2_recompiled_functions.h ps2_recompiled_stubs.h)
    file(SHA256 "${_gen}/${f}" _s)
    string(APPEND _sha_all "${_s}")
  endforeach()
  string(SHA256 KAMATA_TREE_SHA "${_sha_all}")
  list(LENGTH _tree_files KAMATA_TREE_COUNT)
  list(REMOVE_DUPLICATES _setup_files)
  list(LENGTH _setup_files KAMATA_SETUP_COUNT)
  set(KAMATA_TREE_FILES "${_tree_files}" PARENT_SCOPE)
  find_package(Git QUIET)
  set(KAMATA_FUKAMI_REV "unknown")
  if(GIT_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${KAMATA_FUKAMI_DIR}" rev-parse --short=10 HEAD
                    OUTPUT_VARIABLE _rev OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _rc)
    if(_rc EQUAL 0)
      set(KAMATA_FUKAMI_REV "${_rev}")
    endif()
  endif()
  set(KAMATA_V0_GEN "${CMAKE_CURRENT_BINARY_DIR}/gen")
  set(KAMATA_V0_GEN "${KAMATA_V0_GEN}" PARENT_SCOPE)
  configure_file("${CMAKE_CURRENT_SOURCE_DIR}/v0_provenance.h.in" "${KAMATA_V0_GEN}/v0_provenance.h" @ONLY)
  message(STATUS "V0: Fukami ${KAMATA_FUKAMI_REV}, ${KAMATA_TREE_COUNT} generated files and ${KAMATA_SETUP_COUNT} of the set-up, sha256 ${KAMATA_TREE_SHA}")

  # Options for everything that includes the generated sources or the layer.
  set(KAMATA_V0_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
  set(KAMATA_V0_DIR "${KAMATA_V0_DIR}" PARENT_SCOPE)
  function(kamata_v0_ee_setup target)
    target_include_directories(${target} PRIVATE "${KAMATA_V0_DIR}/ee" "${KAMATA_V0_GEN}" "${KAMATA_V0_DIR}")
    target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS PS2_FUNCTION_LOG_TRACKER)
    if(MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
      # The generated code calls _mm_blendv_ps (SSE4.1) directly.
      target_compile_options(${target} PRIVATE /clang:-msse4.1)
    endif()
    kamata_sim_target(${target})
    kamata_sanitize(${target})
  endfunction()

  add_library(kamata_v0_ee STATIC ee/ee_stubs.cpp)
  target_link_libraries(kamata_v0_ee PUBLIC kamata_census)
  kamata_v0_ee_setup(kamata_v0_ee)

  # The generated tree, compiled in place, without Kamata's warning set
  # (generated code). A static library, so a test pulls in only what it uses.
  add_library(kamata_v0_update_tree STATIC ${_tree_srcs})
  target_include_directories(kamata_v0_update_tree PRIVATE "${_gen}")
  target_link_libraries(kamata_v0_update_tree PUBLIC kamata_v0_ee)
  kamata_v0_ee_setup(kamata_v0_update_tree)

  # The HUD driver (0x218060) and the float to int it uses (0x2D2C40 and its unpacking helper), for the check of src/sim/hud_driver.cpp (tests/v1/v0_hud_driver.cpp):
  # compiled in place like the tree, from the committed output of Fukami; the callees that draw are recorders of the test.
  set(_hud_srcs "")
  foreach(f sub_00218060_0x218060.cpp sub_002D2C40_0x2d2c40.cpp sub_002D2348_0x2d2348.cpp sub_00251E78_0x251e78.cpp sub_002538F0_0x2538f0.cpp sub_002524E0_0x2524e0.cpp sub_00217E78_0x217e78.cpp)
    list(APPEND _hud_srcs "${_gen}/${f}")
  endforeach()
  add_library(kamata_v0_hud STATIC ${_hud_srcs})
  target_include_directories(kamata_v0_hud PRIVATE "${_gen}")
  target_link_libraries(kamata_v0_hud PUBLIC kamata_v0_ee)
  kamata_v0_ee_setup(kamata_v0_hud)

  # A section done (0x2149E0, with the checkpoint race's time extension) and its callee 0x2146B0, for the check of stepSectionDone (tests/v1/v0_section_done.cpp): compiled in place like
  # the tree; the voice start 0x2963F0 is a recorder of the test and 0x211AA0 is the tree's.
  set(_section_srcs "")
  foreach(f sub_002149E0_0x2149e0.cpp sub_002146B0_0x2146b0.cpp sub_002D2C40_0x2d2c40.cpp sub_002D2348_0x2d2348.cpp)
    list(APPEND _section_srcs "${_gen}/${f}")
  endforeach()
  add_library(kamata_v0_section STATIC ${_section_srcs})
  target_include_directories(kamata_v0_section PRIVATE "${_gen}")
  target_link_libraries(kamata_v0_section PUBLIC kamata_v0_ee)
  kamata_v0_ee_setup(kamata_v0_section)

  # The sound flush (0x294F08 with the reverb flush 0x294B00, the follow of the levels 0x294230, the marks 0x294C98, the ramps 0x294EA8 and the command appender 0x294880), for the check of
  # src/sim/sound_flush_stage.h (tests/v1/v0_sound_flush.cpp): compiled in place like the tree; the functions it calls outside the tree are host stand-ins of the test.
  set(_sound_srcs "")
  foreach(f sub_00294F08_0x294f08.cpp sub_00294B00_0x294b00.cpp sub_00294230_0x294230.cpp sub_00294C98_0x294c98.cpp sub_00294EA8_0x294ea8.cpp sub_00294880_0x294880.cpp)
    list(APPEND _sound_srcs "${_gen}/${f}")
  endforeach()
  add_library(kamata_v0_sound STATIC ${_sound_srcs})
  target_include_directories(kamata_v0_sound PRIVATE "${_gen}")
  target_link_libraries(kamata_v0_sound PUBLIC kamata_v0_ee)
  kamata_v0_ee_setup(kamata_v0_sound)

  # The streamed slots' callbacks and channel functions (the refill 0x297288, the prepared 0x297908, the finished 0x297858, the lookup 0x2971A0, the voice release 0x2967B0, the two
  # files that hold the channel functions 0x297F70 (in 0x297CC0) and 0x298668 (in 0x298390), and the flow's calls 0x2A1118, 0x2A13A0, 0x2A1360 and 0x2A12F0 with what they call, the second channel function 0x2986F0 in 0x298390 and the flush's seam 0x2971F8 with 0x297180 and 0x297070, the ramp raise 0x299438 with its level 0x299388 and the reset 0x29A3F0), for the check of src/sim/sound_stream.h (tests/v1/v0_sound_streams.cpp): compiled in place
  # like the tree; what they call outside this set is a stand-in of the test.
  set(_stream_srcs "")
  foreach(f sub_00297288_0x297288.cpp sub_00297908_0x297908.cpp sub_00297858_0x297858.cpp sub_002971A0_0x2971a0.cpp sub_002967B0_0x2967b0.cpp sub_00297CC0_0x297cc0.cpp sub_00298390_0x298390.cpp
          sub_002981D8_0x2981d8.cpp sub_002982F8_0x2982f8.cpp sub_00298348_0x298348.cpp sub_00297C88_0x297c88.cpp sub_00292FE0_0x292fe0.cpp sub_00293000_0x293000.cpp sub_00294D20_0x294d20.cpp
          sub_002A1010_0x2a1010.cpp sub_002A1118_0x2a1118.cpp sub_002A12F0_0x2a12f0.cpp sub_002A1360_0x2a1360.cpp sub_002A13A0_0x2a13a0.cpp
          sub_00297008_0x297008.cpp sub_00297180_0x297180.cpp sub_002971F8_0x2971f8.cpp
          sub_00297C38_0x297c38.cpp sub_00297C70_0x297c70.cpp sub_00298B40_0x298b40.cpp sub_00298C38_0x298c38.cpp sub_00298E40_0x298e40.cpp sub_00298F28_0x298f28.cpp sub_002A0E48_0x2a0e48.cpp
          sub_002965D8_0x2965d8.cpp sub_00294C78_0x294c78.cpp sub_00212118_0x212118.cpp sub_00299438_0x299438.cpp sub_00299388_0x299388.cpp sub_0029A3F0_0x29a3f0.cpp)
    list(APPEND _stream_srcs "${_gen}/${f}")
  endforeach()
  add_library(kamata_v0_streams STATIC ${_stream_srcs})
  target_include_directories(kamata_v0_streams PRIVATE "${_gen}")
  target_link_libraries(kamata_v0_streams PUBLIC kamata_v0_ee)
  kamata_v0_ee_setup(kamata_v0_streams)

  # The particles' ageing (0x2090B8 and the per-particle step 0x208BE0), for the check of src/sim/particle_ageing.h (tests/v1/v0_particle_ageing.cpp): compiled in place like the tree.
  add_library(kamata_v0_particles STATIC "${_gen}/sub_002090B8_0x2090b8.cpp" "${_gen}/sub_00208BE0_0x208be0.cpp")
  target_include_directories(kamata_v0_particles PRIVATE "${_gen}")
  target_link_libraries(kamata_v0_particles PUBLIC kamata_v0_ee)
  kamata_v0_ee_setup(kamata_v0_particles)

  # The logo screen's functions (0x2B7CC8, 0x2B7D48, 0x2B7D70, 0x2B7DA8 and the parts' tick 0x2B8DE0), for the check of src/ui/logo (v0_logo.cpp): compiled in place like the tree.
  set(_logo_srcs "")
  foreach(f sub_002B7CC8_0x2b7cc8.cpp sub_002B7D48_0x2b7d48.cpp sub_002B7D70_0x2b7d70.cpp sub_002B7DA8_0x2b7da8.cpp sub_002B8DE0_0x2b8de0.cpp)
    list(APPEND _logo_srcs "${_gen}/${f}")
  endforeach()
  add_library(kamata_v0_logo STATIC ${_logo_srcs})
  target_include_directories(kamata_v0_logo PRIVATE "${_gen}")
  target_link_libraries(kamata_v0_logo PUBLIC kamata_v0_ee)
  kamata_v0_ee_setup(kamata_v0_logo)

  add_executable(v0_logo v0_logo.cpp)
  target_include_directories(v0_logo PRIVATE ${CMAKE_SOURCE_DIR}/src)
  target_link_libraries(v0_logo PRIVATE kamata_v0_logo kamata_ui kamata_view kamata_census kamata_core)
  kamata_v0_ee_setup(v0_logo)
  if(MSVC)
    target_link_options(v0_logo PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME v0_logo COMMAND v0_logo)

  # The title's handler (0x24EBB8) with its callees stubbed in the test, for the check of src/ui/title (v0_title.cpp).
  add_library(kamata_v0_title STATIC "${_gen}/sub_0024EBB8_0x24ebb8.cpp")
  target_include_directories(kamata_v0_title PRIVATE "${_gen}")
  target_link_libraries(kamata_v0_title PUBLIC kamata_v0_ee)
  kamata_v0_ee_setup(kamata_v0_title)

  add_executable(v0_title v0_title.cpp)
  target_include_directories(v0_title PRIVATE ${CMAKE_SOURCE_DIR}/src)
  target_link_libraries(v0_title PRIVATE kamata_v0_title kamata_ui_title kamata_view kamata_core)
  kamata_v0_ee_setup(v0_title)
  if(MSVC)
    target_link_options(v0_title PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME v0_title COMMAND v0_title)

  # The career's rules (K8 C2, src/career/rules): the award list, the distance, the history insert, the points countdown, the options, the packed colour and the password coder, compiled in place and
  # run against the ports (v0_career_rules.cpp); the sound, pad and text callees are stubs in the test.
  set(_career_srcs "")
  foreach(f sub_0024D008_0x24d008.cpp sub_00251240_0x251240.cpp sub_00251620_0x251620.cpp sub_0028B990_0x28b990.cpp sub_00273FA8_0x273fa8.cpp sub_00274B08_0x274b08.cpp
            sub_0027A1A8_0x27a1a8.cpp sub_0024D6B8_0x24d6b8.cpp sub_00290750_0x290750.cpp sub_002904A8_0x2904a8.cpp sub_00290670_0x290670.cpp sub_00290570_0x290570.cpp
            sub_002905A0_0x2905a0.cpp sub_002905D0_0x2905d0.cpp sub_002906F8_0x2906f8.cpp sub_002906C8_0x2906c8.cpp)
    list(APPEND _career_srcs "${_gen}/${f}")
  endforeach()
  add_library(kamata_v0_career STATIC ${_career_srcs})
  target_include_directories(kamata_v0_career PRIVATE "${_gen}")
  target_link_libraries(kamata_v0_career PUBLIC kamata_v0_ee)
  kamata_v0_ee_setup(kamata_v0_career)

  add_executable(v0_career_rules v0_career_rules.cpp)
  target_include_directories(v0_career_rules PRIVATE ${CMAKE_SOURCE_DIR}/src)
  target_link_libraries(v0_career_rules PRIVATE kamata_v0_career kamata_career kamata_core)
  kamata_v0_ee_setup(v0_career_rules)
  if(MSVC)
    target_link_options(v0_career_rules PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME v0_career_rules COMMAND v0_career_rules)

  # The pad record's history (0x20FA88: the buttons let go, the repeat, the counter, the decision and the cancel; a leaf outside the update tree), for the check of src/sim/pad_menu_words.h
  # (v0_pad_words.cpp): compiled in place like the tree.
  add_library(kamata_v0_pad STATIC "${_gen}/sub_0020FA88_0x20fa88.cpp")
  target_include_directories(kamata_v0_pad PRIVATE "${_gen}")
  target_link_libraries(kamata_v0_pad PUBLIC kamata_v0_ee)
  kamata_v0_ee_setup(kamata_v0_pad)

  add_executable(v0_pad_words v0_pad_words.cpp)
  target_include_directories(v0_pad_words PRIVATE ${CMAKE_SOURCE_DIR}/src)
  target_link_libraries(v0_pad_words PRIVATE kamata_v0_pad kamata_sim kamata_core)
  kamata_v0_ee_setup(v0_pad_words)
  if(MSVC)
    target_link_options(v0_pad_words PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME v0_pad_words COMMAND v0_pad_words)

  # Proof 1: one leaf against a hand-written port, fuzzed.
  add_executable(v0_204c28 v0_204c28.cpp)
  target_link_libraries(v0_204c28 PRIVATE kamata_v0_update_tree kamata_census kamata_core)
  kamata_v0_ee_setup(v0_204c28)
  if(MSVC)
    target_link_options(v0_204c28 PRIVATE /INCREMENTAL:NO)
  endif()
  add_test(NAME v0_204c28 COMMAND v0_204c28)

  # Proof 2: the whole tree compiles under this layer and links from the root
  # (sub_002045E8), so every callee resolves. Never called here. The proof is the link, part of the
  # build (`all`): the program asserts nothing at run time, so it is not a ctest test (test review 2026-11-24).
  add_executable(v0_tree_link v0_tree_link.cpp)
  target_link_libraries(v0_tree_link PRIVATE kamata_v0_update_tree)
  kamata_v0_ee_setup(v0_tree_link)
endif()
