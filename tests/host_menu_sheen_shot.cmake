# The car select's sheen (K8 playtest 3, docs/status/k8/playtest-3-sheen.md): `kamata --menus` with Start every 30 ticks and Right at 435 (the Grand Prix path).
# 1. The list at tick 1113 (597 x 448): `host_menu_sheen_probe.py car` checks the mean colour of three boxes on the list car's highlights against the game's frame t-2204 (within 6 of 255).
# 2. The colour page's engine at tick 1254 (2388 x 1792, four times the oracle's frames, which are drawn at scale 4): `host_menu_sheen_probe.py engine` box-reduces it and checks the engine's luminance
#    percentiles 99 and 99.5 (its thin highlights) against the oracle's field 2347 (within 10).
# Region measures, not pixel hashes: they hold across adapters. A list tick is among each run's shots (the car set is built at a listed tick). Exit 77 (skipped) with no disc or no adapter.
#   -DKAMATA=<exe> -DPYTHON=<python> -DPROBE=<host_menu_sheen_probe.py> -DWORK=<dir>
if(NOT DEFINED ENV{KAMATA_DISC_CHD} AND NOT DEFINED ENV{KAMATA_DISC_FOLDER})
  message(STATUS "no disc: skipped")
  cmake_language(EXIT 77)
endif()
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
set(_presses "")
foreach(_t RANGE 30 1290 30)
  list(APPEND _presses --press start@${_t})
endforeach()
list(APPEND _presses --press right@435)

function(shoot name size last shots)
  execute_process(COMMAND "${KAMATA}" --menus --shot ${last} --shots ${shots} --size ${size} --out "${WORK}/${name}.png" ${_presses} RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  message(STATUS "${_out}${_err}")
  if(_err MATCHES "no graphics device:")
    message(STATUS "no adapter could run the renderer: skipped")
    cmake_language(EXIT 77)
  endif()
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "kamata --menus --shots ${shots} exited ${_rc}")
  endif()
endfunction()

function(probe mode file)
  if(NOT EXISTS "${file}")
    message(FATAL_ERROR "no picture was written to ${file}")
  endif()
  execute_process(COMMAND "${PYTHON}" -I "${PROBE}" ${mode} "${file}" RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  message(STATUS "${_out}${_err}")
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "the ${mode}'s sheen is not the game's (probe exit ${_rc})")
  endif()
endfunction()

shoot(list 597x448 1263 1073,1113,1233,1263)
probe(car "${WORK}/list-1113.png")
shoot(engine 2388x1792 1254 1113,1254)
probe(engine "${WORK}/engine-1254.png")
