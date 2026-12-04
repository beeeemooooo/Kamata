# The HUD's files over the user's own disc: `kamatatool hud-art` composes the files of each of the 27 HUD kinds into two image memories and counts the sprites of
# the executable's table whose first cell they write and reads the needle files, asserting the counts and the digests of docs/BASELINES.md ("K3 R5, slice 1" and "K3 R5, needle").
# Usage: cmake -DTOOL=<kamatatool> -P hud_disc_tests.cmake
# The disc is the user's and is not in the repository: KAMATA_DISC_FOLDER names the extracted files, KAMATA_DISC_CHD the CHD image. With neither set the test is
# skipped (ctest shows it as skipped through SKIP_REGULAR_EXPRESSION), never passed.
# One pass (test assets_hud_disc, every preset): the folder when there is a folder, else the CHD. The CHD pass that asserts the same constants as the folder is part of
# assets_disc_equality (disc_tests.cmake), which reads the constants from hud_disc_expected.cmake too.
if(NOT TOOL)
  message(FATAL_ERROR "TOOL not set")
endif()
set(folder "$ENV{KAMATA_DISC_FOLDER}")
set(chd "$ENV{KAMATA_DISC_CHD}")
if(NOT folder AND NOT chd)
  message("KAMATA_SKIP: set KAMATA_DISC_FOLDER (the extracted disc) and/or KAMATA_DISC_CHD (the CHD image) to run the HUD disc test")
  return()
endif()
include(${CMAKE_CURRENT_LIST_DIR}/hud_disc_expected.cmake)
function(run_tool label)
  execute_process(COMMAND ${TOOL} ${ARGN} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  message("${label}:
${out}${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${label}: kamatatool ${ARGN} exited ${rc}")
  endif()
endfunction()
if(folder)
  run_tool("HUD files of the folder" hud-art ${folder} ${hud_expected})
else()
  run_tool("HUD files of the CHD" hud-art ${chd} ${hud_expected})
endif()
