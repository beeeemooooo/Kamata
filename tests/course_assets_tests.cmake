# The course side of the renderer's assets over the user's own disc: `kamatatool course-assets-survey` lifts every course's visibility
# lists, props file and textures (read from the course's texture chain, every sampled texel and palette entry checked on two fills of
# the image memory) and asserts the counts and digests of docs/BASELINES.md ("K3 R2a"; the race keys' translucency: "K8 memory", P1).
# Usage: cmake -DTOOL=<kamatatool> -P course_assets_tests.cmake
# The disc is the user's and is not in the repository: KAMATA_DISC_FOLDER names the extracted files, KAMATA_DISC_CHD the CHD image.
# With neither set the test is skipped (ctest shows it as skipped through SKIP_REGULAR_EXPRESSION), never passed.
# -DPASSES=main (the default; test assets_course_assets_disc, every preset): one pass, the folder on eight threads when there is a folder, else the CHD on four threads.
# -DPASSES=equality (test assets_course_assets_disc_equality, gate only, not registered under ASan): the passes main leaves out, each asserting the same constants: the folder on one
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
if(NOT folder AND NOT chd)
  message("KAMATA_SKIP: set KAMATA_DISC_FOLDER (the extracted disc) and/or KAMATA_DISC_CHD (the CHD image) to run the course assets tests")
  return()
endif()
if(PASSES STREQUAL "equality" AND NOT folder)
  message("KAMATA_SKIP: the equality passes need KAMATA_DISC_FOLDER (the one-thread pass and the comparison with the CHD)")
  return()
endif()

# keys_unwritten=1: one key of course 44 reads a 32 x 4 mip level that the chain does not write where the level rule puts it (the rule for
# levels smaller than a block is not known: docs/formats/COURSE_MODEL.md, 8).
set(expected --expect courses=15 --expect courses_read=15 --expect keys=4868 --expect keys_mipmapped=495 --expect keys_unwritten=1
             --expect keys_over_car_cache=0 --expect keys_with_palette_offset=0 --expect redraw_unwritten_courses=0 --expect texture_digest=66f669f98acdf803
             --expect visibility_lists=11768 --expect visibility_blocks=239103 --expect visibility_digest=78c95cb53f0dc99d
             --expect props_parts=300 --expect props_keys=87 --expect props_keys_unwritten=0 --expect props_keys_unwritten_without_frames=0 --expect props_keys_over_car_cache=0 --expect props_draws_without_picture=3
             --expect course_keys_changed_by_props=2570 --expect props_digest=59b9f403f0a280d4
             --expect race_keys=4868 --expect race_keys_translucent=2254 --expect race_keys_translucent_disagree=0)
# race_keys_translucent_disagree=0 (docs/status/k8/memory.md P1): a race key's translucency read from its indices and palette (`assets::hasTranslucentTexel`, what the scene classifies a cut texture's
# materials by) is its expansion's, on every course.

# The animated props' textures (docs/formats/COURSE_MODEL.md 9, D65; BASELINES "K3b B4"): the props file's 24 chains of 14 courses played over the course's memory. The defaults change nothing in any course (the course chain
# alone is the base), the chains are the same bytes in all 14 (31,388 runs in 49 pages and 28 palettes, 2,994,404 bytes), and the keys each patch changes are counted over the race's requests.
set(animated --expect courses=15 --expect courses_with_chains=14 --expect courses_defaults_change_nothing=14 --expect keys=4768 --expect keys_small=2218 --expect keys_big=2584 --expect keys_both=2176
             --expect pages_changed=49 --expect palettes_changed=28 --expect runs=31388 --expect variant_bytes=2994404 --expect largest_course_variant_bytes=213886 --expect digest=00cdf55a5fd32815)

function(run_tool label)
  execute_process(COMMAND ${TOOL} ${ARGN} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  message("${label}:\n${out}${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${label}: kamatatool ${ARGN} exited ${rc}")
  endif()
endfunction()

if(PASSES STREQUAL "main")
  if(folder)
    run_tool("course assets of the folder, eight threads" course-assets-survey ${folder} --threads 8 ${expected})
    run_tool("animated props of the folder, eight threads" animated-props-survey ${folder} --threads 8 ${animated})
  else()
    run_tool("course assets of the CHD" course-assets-survey ${chd} --threads 4 ${expected})
    run_tool("animated props of the CHD" animated-props-survey ${chd} --threads 4 ${animated})
  endif()
else()
  run_tool("course assets of the folder, one thread" course-assets-survey ${folder} --threads 1 ${expected})
  run_tool("animated props of the folder, one thread" animated-props-survey ${folder} --threads 1 ${animated})
  if(chd)
    run_tool("course assets of the CHD" course-assets-survey ${chd} --threads 4 ${expected})
    run_tool("animated props of the CHD" animated-props-survey ${chd} --threads 4 ${animated})
  endif()
endif()
message(STATUS "course assets tests (${PASSES}) OK")
