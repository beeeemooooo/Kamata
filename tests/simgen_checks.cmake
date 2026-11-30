# The simulation's generated records in one test (simgen_selftest; until the test review of 2026-11-24 seven tests: simgen_car_records, _race_records, _words_records,
# _spec_records, _model_records, simgen_selftest and simgen_fragments_test). Each step is its own `python -I` run; every step runs and every failure is reported before the
# test fails.
#  - the generated records (src/sim/car_record.h, tests/v1/thunks/car_map.h, ...) are what their tables give (docs/behaviour/<record>-fields.tsv), for each record;
#  - the generator's self-test;
#  - the field-table fragments (docs/behaviour/<record>-fields.d): put in, refused when two rename a row, folded back (tools/simgen/test_gen_records.py).
# Usage: cmake -DPYTHON=<python> -DSOURCE=<source dir> -P simgen_checks.cmake
if(NOT PYTHON OR NOT SOURCE)
  message(FATAL_ERROR "PYTHON and SOURCE must be set")
endif()

set(_failed "")
function(step name)
  execute_process(COMMAND ${PYTHON} -I ${ARGN} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
  message("${name}: exit ${rc}\n${out}")
  if(NOT rc EQUAL 0)
    set(_failed "${_failed} ${name}" PARENT_SCOPE)
  endif()
endfunction()

foreach(_record car race words spec model)
  step(${_record}_records ${SOURCE}/tools/simgen/gen_records.py ${SOURCE} ${_record} --check)
endforeach()
step(selftest ${SOURCE}/tools/simgen/gen_records.py ${SOURCE} --selftest)
step(fragments_test ${SOURCE}/tools/simgen/test_gen_records.py)

if(NOT _failed STREQUAL "")
  message(FATAL_ERROR "simgen steps failed:${_failed}")
endif()
