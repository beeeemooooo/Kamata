# Runs the kamatatool command line over files written by replay_test --emit.
# Usage: cmake -DREPLAY_TESTS=<exe> -DORACLE_TESTS=<exe> -DTOOL=<exe> -DWORK=<dir> -P kamatatool_cli.cmake
foreach(v REPLAY_TESTS ORACLE_TESTS TOOL WORK)
  if(NOT ${v})
    message(FATAL_ERROR "${v} not set")
  endif()
endforeach()
file(REMOVE_RECURSE ${WORK})
file(MAKE_DIRECTORY ${WORK})
execute_process(COMMAND ${REPLAY_TESTS} --emit ${WORK} RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "replay_test --emit failed (${rc})")
endif()

function(run_tool expect_rc expect_text)
  execute_process(COMMAND ${TOOL} ${ARGN} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc EQUAL ${expect_rc})
    message(FATAL_ERROR "kamatatool ${ARGN}: exit ${rc}, expected ${expect_rc}\n${out}${err}")
  endif()
  if(NOT "${expect_text}" STREQUAL "")
    string(FIND "${out}${err}" "${expect_text}" pos)
    if(pos EQUAL -1)
      message(FATAL_ERROR "kamatatool ${ARGN}: output lacks '${expect_text}'\n${out}${err}")
    endif()
  endif()
endfunction()

# The fingerprint the tool prints is the one the replay written by this build carries.
execute_process(COMMAND ${TOOL} maths-fingerprint OUTPUT_VARIABLE fingerprint RESULT_VARIABLE rc)
string(STRIP "${fingerprint}" fingerprint)
if(NOT rc EQUAL 0 OR NOT fingerprint MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "maths-fingerprint: exit ${rc}, output '${fingerprint}'")
endif()
run_tool(0 "${fingerprint}" replay-info ${WORK}/mine.krpl)
run_tool(0 "ticks            2 (2 port(s), 3 byte record(s), 1 byte tick record)" replay-info ${WORK}/mine.krpl)
run_tool(1 "cannot reproduce: maths layer" replay-info ${WORK}/other.krpl)
run_tool(2 "checksum mismatch" replay-info ${WORK}/damaged.krpl)
run_tool(2 "cannot open" replay-info ${WORK}/missing.krpl)
run_tool(2 "usage: kamatatool replay-info" replay-info)
run_tool(2 "unknown command" no-such-command)
run_tool(2 "usage: kamatatool cinematic-survey" cinematic-survey)             # no disc
run_tool(2 "usage: kamatatool pack-sections" pack-sections)                     # no disc or entry
run_tool(2 "usage: kamatatool pack-sections" pack-sections disc.chd)            # no entry
run_tool(2 "usage: kamatatool scenery-facts" scenery-facts)                   # no disc, replay or tick
run_tool(2 "usage: kamatatool scenery-facts" scenery-facts disc.chd replay.krpl)   # no tick
run_tool(2 "usage: kamatatool loading-draw" loading-draw)                                # no disc, counter or file
run_tool(2 "usage: kamatatool loading-draw" loading-draw disc.chd --out x.png)          # no counter
run_tool(2 "usage: kamatatool loading-draw" loading-draw disc.chd --counter 0 --out x.png)   # the counters start at 1
run_tool(2 "usage: kamatatool menu-draw" menu-draw)                                   # no disc, trace or file
run_tool(2 "usage: kamatatool menu-draw" menu-draw disc.chd --out x.png)              # no trace
run_tool(2 "usage: kamatatool settings-check" settings-check)                         # no disc
run_tool(2 "usage: kamatatool settings-check" settings-check disc.chd --size 0x0)     # a size that is none

# oracle-replay over the files oracle_import_test --emit writes: the importer end to end.
execute_process(COMMAND ${ORACLE_TESTS} --emit ${WORK} RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "oracle_import_test --emit failed (${rc})")
endif()
run_tool(0 "3 ticks, 3 pad admissions (2 read by some tick)" oracle-replay ${WORK}/ticks.kotk ${WORK}/pad.jsonl ${WORK}/oracle.krpl ${WORK}/workload.txt)
run_tool(0 "ticks            3 (2 port(s), 32 byte record(s), 0 byte tick record)" replay-info ${WORK}/oracle.krpl)
run_tool(0 "oracle-import v0" replay-info ${WORK}/oracle.krpl)
run_tool(2 "checksum mismatch" oracle-replay ${WORK}/ticks_damaged.kotk ${WORK}/pad.jsonl ${WORK}/x.krpl)
run_tool(2 "malformed pad_initial" oracle-replay ${WORK}/ticks.kotk ${WORK}/pad.jsonl ${WORK}/x.krpl ${WORK}/workload_bad.txt)
run_tool(2 "cannot open" oracle-replay ${WORK}/missing.kotk ${WORK}/pad.jsonl ${WORK}/x.krpl)
run_tool(2 "usage: kamatatool oracle-replay" oracle-replay ${WORK}/ticks.kotk)
run_tool(2 "cannot create" oracle-replay ${WORK}/ticks.kotk ${WORK}/pad.jsonl ${WORK}/no-such-dir/x.krpl)

# The disc commands over made-up folders: usage, refusals, and a comparison that finds the byte that differs.
file(MAKE_DIRECTORY ${WORK}/da ${WORK}/db)
file(WRITE ${WORK}/da/x.txt "abc")
file(WRITE ${WORK}/db/x.txt "abc")
file(WRITE ${WORK}/da/y.txt "abc")
file(WRITE ${WORK}/db/y.txt "abd")
file(WRITE ${WORK}/da/z.txt "1")
run_tool(2 "usage: kamatatool disc-survey" disc-survey)
run_tool(2 "usage: kamatatool sound-survey" sound-survey)
run_tool(2 "usage: kamatatool oracle-sound" oracle-sound)
run_tool(2 "too short" oracle-sound ${WORK}/da/x.txt)
run_tool(2 "SYSTEM.CNF" sound-survey ${WORK}/da)
run_tool(2 "unknown argument" disc-survey ${WORK}/da --bogus)
run_tool(2 "--threads wants a number" disc-survey ${WORK}/da --threads 0)
run_tool(2 "cannot open" disc-survey ${WORK}/missing.chd)
run_tool(2 "SYSTEM.CNF" disc-survey ${WORK}/da)
run_tool(2 "usage: kamatatool geometry-survey" geometry-survey)
run_tool(2 "unknown argument" geometry-survey ${WORK}/da --bogus)
run_tool(2 "--threads wants a number" geometry-survey ${WORK}/da --threads 0)
run_tool(2 "--expect wants key=value" geometry-survey ${WORK}/da --expect nonsense)
run_tool(2 "cannot open" geometry-survey ${WORK}/missing.chd)
run_tool(2 "SYSTEM.CNF" geometry-survey ${WORK}/da)
run_tool(2 "usage: kamatatool animated-props-survey" animated-props-survey)
run_tool(2 "unknown argument" animated-props-survey ${WORK}/da --bogus)
run_tool(2 "--threads wants a number" animated-props-survey ${WORK}/da --threads 0)
run_tool(2 "--expect wants key=value" animated-props-survey ${WORK}/da --expect nonsense)
run_tool(2 "cannot open" animated-props-survey ${WORK}/missing.chd)
run_tool(2 "SYSTEM.CNF" animated-props-survey ${WORK}/da)
run_tool(2 "usage: kamatatool geometry-oracle" geometry-oracle)
run_tool(2 "usage: kamatatool geometry-oracle" geometry-oracle ${WORK}/da)
run_tool(2 "SYSTEM.CNF" geometry-oracle ${WORK}/da ${WORK}/da)
run_tool(2 "usage: kamatatool disc-compare" disc-compare ${WORK}/da)
run_tool(2 "usage: kamatatool gate-v7" gate-v7)
run_tool(2 "kamatatool: unknown or incomplete argument" gate-v7 ${WORK}/da --bogus)
run_tool(2 "cannot open" disc-compare ${WORK}/da ${WORK}/missing.chd)
run_tool(0 "same          1 files, 3 bytes" disc-compare ${WORK}/da ${WORK}/db x.txt)
run_tool(1 "differs at byte 2" disc-compare ${WORK}/da ${WORK}/db y.txt)
run_tool(1 "second disc" disc-compare ${WORK}/da ${WORK}/db z.txt)
run_tool(1 "differs at byte 2" disc-compare ${WORK}/da ${WORK}/db)

# The footage ranges of demo-draw and title-draw are refused before any disc is opened: A after B, no range, a range twice, a range with no output.
run_tool(2 "demo-draw <disc" demo-draw ${WORK}/da --ticks 5-3 --out ${WORK}/r)
run_tool(2 "demo-draw <disc" demo-draw ${WORK}/da --ticks 5 --out ${WORK}/r)
run_tool(2 "demo-draw <disc" demo-draw ${WORK}/da --ticks 1-2 --ticks 3-4 --out ${WORK}/r)
run_tool(2 "demo-draw <disc" demo-draw ${WORK}/da --ticks 1-2)
run_tool(2 "title-draw <disc" title-draw ${WORK}/da --fields 3600-3590 --out ${WORK}/r)
run_tool(2 "title-draw <disc" title-draw ${WORK}/da --fields 3600-3601)
run_tool(2 "title-draw <disc" title-draw ${WORK}/da --fields 3000-3001 --out ${WORK}/r)

run_tool(0 "replay-info <file.krpl>" help)
run_tool(0 "animated-props-survey <disc>" help)
message(STATUS "kamatatool CLI OK")
