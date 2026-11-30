# The HUD's files over the user's own disc: `kamatatool hud-art` composes the files of each of the 27 HUD kinds into two image memories and counts the sprites of
# the executable's table whose first cell they write and reads the needle files, asserting the counts and the digests of docs/BASELINES.md ("K3 R5, slice 1" and "K3 R5, needle").
# Usage: cmake -DTOOL=<kamatatool> -P hud_disc_tests.cmake
# The disc is the user's and is not in the repository: KAMATA_DISC_FOLDER names the extracted files, KAMATA_DISC_CHD the CHD image. With neither set the test is
# skipped (ctest shows it as skipped through SKIP_REGULAR_EXPRESSION), never passed.
# -DPASSES=main (the default; test assets_hud_disc, every preset): one pass, the folder when there is a folder, else the CHD.
# -DPASSES=equality (test assets_hud_disc_equality, gate only, not registered under ASan): the CHD pass, asserting the same constants as the folder; skipped with KAMATA_SKIP unless
# both a folder and a CHD are set.
if(NOT PASSES)
  set(PASSES main)
endif()
if(NOT PASSES STREQUAL "main" AND NOT PASSES STREQUAL "equality")
  message(FATAL_ERROR "PASSES must be main or equality, not ${PASSES}")
endif()
if(NOT TOOL)
  message(FATAL_ERROR "TOOL not set")
endif()
set(folder "$ENV{KAMATA_DISC_FOLDER}")
set(chd "$ENV{KAMATA_DISC_CHD}")
if(NOT folder AND NOT chd)
  message("KAMATA_SKIP: set KAMATA_DISC_FOLDER (the extracted disc) and/or KAMATA_DISC_CHD (the CHD image) to run the HUD disc test")
  return()
endif()
if(PASSES STREQUAL "equality" AND (NOT folder OR NOT chd))
  message("KAMATA_SKIP: the equality pass compares the folder with the CHD: set both KAMATA_DISC_FOLDER and KAMATA_DISC_CHD")
  return()
endif()
set(expected --expect kinds=27 --expect kinds_without_files=0 --expect kinds_not_composed=0 --expect sprites_written=4976 --expect sprites_unwritten=2854
             --expect digest=dfc176901ac225b1 --expect needle_kinds=15 --expect needle_files=11 --expect needle_failures=0 --expect needle_strips=209 --expect needle_vertices=1049
             --expect needle_digest=e2db519c440523df
             --expect art_sheets=23 --expect art_sprites=221 --expect art_failures=0 --expect art_digest=0203de09c6c4400f)
function(run_tool label)
  execute_process(COMMAND ${TOOL} ${ARGN} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  message("${label}:
${out}${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${label}: kamatatool ${ARGN} exited ${rc}")
  endif()
endfunction()
if(PASSES STREQUAL "equality")
  run_tool("HUD files of the CHD" hud-art ${chd} ${expected})
elseif(folder)
  run_tool("HUD files of the folder" hud-art ${folder} ${expected})
else()
  run_tool("HUD files of the CHD" hud-art ${chd} ${expected})
endif()
