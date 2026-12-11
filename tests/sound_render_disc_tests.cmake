# The scripted examples of `kamatatool sound-render` on the user's disc, with the game's output stage: the mixer's hash must be the recorded one (docs/BASELINES.md "K4 gate determinism").
# Usage: cmake -DTOOL=<kamatatool> -DSCRIPTS=<tools/kamatatool> -DWORK=<dir> -P sound_render_disc_tests.cmake
# Skipped (KAMATA_SKIP), never passed, with no disc: KAMATA_DISC_FOLDER or KAMATA_DISC_CHD.
if(NOT TOOL OR NOT SCRIPTS OR NOT WORK)
  message(FATAL_ERROR "TOOL, SCRIPTS and WORK must be set")
endif()
if(NOT "$ENV{KAMATA_DISC_FOLDER}" STREQUAL "")
  set(disc "$ENV{KAMATA_DISC_FOLDER}")
elseif(NOT "$ENV{KAMATA_DISC_CHD}" STREQUAL "")
  set(disc "$ENV{KAMATA_DISC_CHD}")
else()
  message("KAMATA_SKIP: set KAMATA_DISC_FOLDER or KAMATA_DISC_CHD to run the sound-render examples")
  return()
endif()
file(MAKE_DIRECTORY "${WORK}")

function(check_example script expected)
  execute_process(COMMAND "${TOOL}" sound-render "${disc}" "${SCRIPTS}/${script}" "${WORK}/${script}.wav" RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT code EQUAL 0)
    message(FATAL_ERROR "sound-render ${script} exited ${code}: ${out}${err}")
  endif()
  if(NOT out MATCHES "hash +([0-9a-f]+)")
    message(FATAL_ERROR "sound-render ${script} printed no hash: ${out}")
  endif()
  if(NOT CMAKE_MATCH_1 STREQUAL expected)
    message(FATAL_ERROR "${script}: the mixer hash is ${CMAKE_MATCH_1}, expected ${expected}. If the mixer or its output stage changed on purpose, record the new hash in docs/BASELINES.md.")
  endif()
  message("${script}: ${CMAKE_MATCH_1}")
endfunction()

check_example(sound_render_example.txt bdb90416df2988a5)
check_example(sound_render_stream_example.txt 249d6bbb53eaf53a)   # moved 2026-12-09 by the console's reverb (BASELINES "The console's reverb"); was d398071e1bdc489e
