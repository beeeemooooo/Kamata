# The two-player race (mode 6) as a split screen, headless (K6 H1a): `kamata --race --two-players --headless --ticks 1500` builds a frame of two views on each tick, and the hash of every view's command
# stream, chained, is the same on every compiler and every run (V7), as are the replay hash and the facts' hash. Stored in docs/BASELINES.md ("K6 H1a"). Exit 77 (skipped) with no disc.
#   -DKAMATA=<exe> -DREPLAY=<hash> -DFACTS=<hash> -DSTREAM=<hash> [-DTHREADS=<n>]
if(NOT DEFINED ENV{KAMATA_DISC_CHD} AND NOT DEFINED ENV{KAMATA_DISC_FOLDER})
  message(STATUS "no disc: skipped")
  cmake_language(EXIT 77)
endif()
if(NOT THREADS)
  set(THREADS 8)
endif()
execute_process(COMMAND "${KAMATA}" --race --two-players --headless --ticks 1500 --threads ${THREADS}
                RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
message(STATUS "${_out}${_err}")
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "kamata --race --two-players --headless exited ${_rc}")
endif()
foreach(_pair "replay hash ${REPLAY}" "view facts hash ${FACTS}" "command stream hash ${STREAM}")
  if(NOT _out MATCHES "${_pair}")
    message(FATAL_ERROR "the output lacks '${_pair}': ${_out}")
  endif()
endforeach()
if(NOT _out MATCHES "1500 frames built")
  message(FATAL_ERROR "not 1500 frames were built: ${_out}")
endif()
