# The geometry tests of the assets layer over the user's own disc: kamatatool lifts every course and car model and asserts the counts
# ("N of N"), the vertex and triangle totals and the digest. With KAMATA_ORACLE_LOADS naming the folder of the oracle's post-load images, each image is lifted as the loader
# left it and compared with the disc (docs/research/k2-oracle-dumps.md).
# Usage: cmake -DTOOL=<kamatatool> -P geometry_tests.cmake
# The disc is the user's and is not in the repository: KAMATA_DISC_FOLDER names the extracted files, KAMATA_DISC_CHD the CHD image.
# With neither set the test is skipped (ctest shows it as skipped through SKIP_REGULAR_EXPRESSION), never passed.
# -DPASSES=main (the default; test assets_geometry_disc, every preset): one survey, the folder on eight threads when there is a folder, else the CHD on four threads, then the
# oracle comparison when KAMATA_ORACLE_LOADS is set (a distinct assertion, kept in main).
# -DPASSES=equality (test assets_geometry_disc_equality, gate only, not registered under ASan): the surveys main leaves out, each asserting the same constants: the folder on one
# thread, and the CHD on four threads when a CHD is set too. Skipped with KAMATA_SKIP without a folder.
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
set(oracle "$ENV{KAMATA_ORACLE_LOADS}")
if(NOT folder AND NOT chd)
  message("KAMATA_SKIP: set KAMATA_DISC_FOLDER (the extracted disc) and/or KAMATA_DISC_CHD (the CHD image) to run the geometry tests")
  return()
endif()
if(PASSES STREQUAL "equality" AND NOT folder)
  message("KAMATA_SKIP: the equality passes need KAMATA_DISC_FOLDER (the one-thread pass and the comparison with the CHD)")
  return()
endif()

# The US release: 15 courses and 18 car models, all lifted, with the totals and the digest of docs/BASELINES.md (K2 D2).
set(expected --expect courses=15 --expect courses_lifted=15 --expect cars=18 --expect cars_lifted=18
             --expect vertices=6468593 --expect triangles=3808285 --expect trail_records=300 --expect digest=e9adcd58d5042d00)

function(run_tool label)
  execute_process(COMMAND ${TOOL} ${ARGN} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  message("${label}:\n${out}${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${label}: kamatatool ${ARGN} exited ${rc}")
  endif()
endfunction()

if(PASSES STREQUAL "equality")
  run_tool("geometry of the folder, one thread" geometry-survey ${folder} --threads 1 ${expected})
  if(chd)
    run_tool("geometry of the CHD" geometry-survey ${chd} --threads 4 ${expected})
  endif()
  message(STATUS "geometry tests (equality) OK")
  return()
endif()
if(folder)
  run_tool("geometry of the folder, eight threads" geometry-survey ${folder} --threads 8 ${expected})
else()
  run_tool("geometry of the CHD" geometry-survey ${chd} --threads 4 ${expected})
endif()
if(oracle)
  if(folder)
    run_tool("the oracle's images against the folder" geometry-oracle ${oracle} ${folder})
  else()
    run_tool("the oracle's images against the CHD" geometry-oracle ${oracle} ${chd})
  endif()
else()
  message("the oracle comparison was not run: KAMATA_ORACLE_LOADS is not set")
endif()
message(STATUS "geometry tests (main) OK")
