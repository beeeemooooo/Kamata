# `kamata --race`'s refusals as a user sees them, one process of the tool each, in one test (host_race_no_disc; until the test review of 2026-11-24 five tests:
# host_race_no_disc, _no_replay_file, _bad_replay, _no_disc_found, _bad_option). Each run's output (both streams) must hold its message; the exit code is not
# checked, as it was not when each was a test with PASS_REGULAR_EXPRESSION. Every run is made and every miss reported before the test fails.
# Usage: cmake -DKAMATA=<kamata.exe> -DNOT_A_REPLAY=<a file that is not a replay> -P host_race_refusals.cmake
if(NOT KAMATA OR NOT NOT_A_REPLAY)
  message(FATAL_ERROR "KAMATA and NOT_A_REPLAY must be set")
endif()

set(_missed 0)
# One refusal: run `kamata` with the arguments after `expect` and look for `expect` (a regular expression) in what it printed.
function(refusal name expect)
  execute_process(COMMAND ${KAMATA} ${ARGN} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out TIMEOUT 120)
  if(out MATCHES "${expect}")
    message("${name}: ok (exit ${rc})")
  else()
    message("${name}: FAIL, no \"${expect}\" in the output (exit ${rc}):\n${out}")
    math(EXPR _m "${_missed} + 1")
    set(_missed ${_m} PARENT_SCOPE)
  endif()
endfunction()

refusal(no_replay_file "replay: cannot open does_not_exist.krpl" --race --headless --disc nowhere does_not_exist.krpl)
refusal(bad_replay "replay: " --race --headless --disc nowhere ${NOT_A_REPLAY})
refusal(no_disc_found "the disc: " --race --headless --disc nowhere)
refusal(bad_option "unknown argument --bogus" --race --bogus)
# No disc anywhere: neither --disc nor the two variables.
unset(ENV{KAMATA_DISC_CHD})
unset(ENV{KAMATA_DISC_FOLDER})
refusal(no_disc "no disc: give --disc" --race --headless)

if(NOT _missed EQUAL 0)
  message(FATAL_ERROR "${_missed} of 5 refusals not as expected")
endif()
