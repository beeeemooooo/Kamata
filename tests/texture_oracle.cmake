# Runs the texture oracle test over the owner's stored oracle table. Usage: cmake -DTEST=<exe> -P texture_oracle.cmake
# One decode against the stored table, the decodes on eight, one, two and three threads each equal to it, and the disc checks (the repeated decodes were the gate-only
# test assets_texture_oracle_equality until the test review of 2026-11-24).
# KAMATA_K2_ORACLE names the folder (local/k2-oracle) with texture-hashes/merged.tsv and chain-bytes/; both are game-derived and outside
# the repository. Without it the test is skipped (ctest shows it as skipped through SKIP_REGULAR_EXPRESSION), never passed.
# With KAMATA_DISC_FOLDER (the extracted disc) the test also paints the cars of the owner's race from the disc and compares their sections' streams with the
# capture's chains; with KAMATA_K2_LOADS too (the oracle's load dumps, one folder per load with heapA.bin) it shows which chains come from the disc and the
# post-load images, and decodes the contexts they make up.
if(NOT TEST)
  message(FATAL_ERROR "TEST not set")
endif()
set(folder "$ENV{KAMATA_K2_ORACLE}")
if(NOT folder)
  message("KAMATA_SKIP: set KAMATA_K2_ORACLE (the folder with texture-hashes/merged.tsv and chain-bytes/) to run the texture oracle test")
  return()
endif()
set(args ${folder})
if(NOT "$ENV{KAMATA_DISC_FOLDER}" STREQUAL "")
  list(APPEND args "$ENV{KAMATA_DISC_FOLDER}")
  if(NOT "$ENV{KAMATA_K2_LOADS}" STREQUAL "")
    list(APPEND args "$ENV{KAMATA_K2_LOADS}")
  endif()
endif()
execute_process(COMMAND ${TEST} ${args} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
message("${out}${err}")
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "texture oracle test exited ${rc}")
endif()
