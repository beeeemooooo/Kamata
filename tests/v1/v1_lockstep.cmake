# V1 over stored oracle snapshots: for each file, the generated tree writes its residual (what differs from the oracle that the
# tree does not cause), then the tree with the ports must reproduce exactly that. Exit 77 (skipped) when no file exists.
# The generated tree's residual size per file is printed: it is the part of the oracle's state that no tree function writes.
# -DGENERATED=<exe> -DPORTED=<exe> -DFILES=<a;b> -DWORK=<dir>
file(MAKE_DIRECTORY "${WORK}")
set(_ran 0)
foreach(file IN LISTS FILES)
  if(NOT EXISTS "${file}")
    message(STATUS "no snapshot ${file}")
    continue()
  endif()
  get_filename_component(_dir "${file}" DIRECTORY)
  get_filename_component(_name "${_dir}" NAME)
  set(_residual "${WORK}/${_name}.residual")
  execute_process(COMMAND "${GENERATED}" "${file}" --write-residual "${_residual}" RESULT_VARIABLE _rc OUTPUT_VARIABLE _out)
  message(STATUS "${_name}, generated tree: ${_out}")
  # A few bytes may differ in a call where the oracle recorded a compare rule event (rules 6 to 8: c.eq, c.lt, c.le, which
  # plain float answers differently for a denormal operand): docs/behaviour/arithmetic.md 3.11 and 6.7. Anything else must
  # be exact. A call where a ported function wrote a denormal (the original flushes it, arithmetic 3.7) may differ by more
  # bytes (--allowance-denormal), because the generated code still in the tree reads the denormal (BASELINES, "K1 batch 5").
  execute_process(COMMAND "${PORTED}" "${file}" --residual "${_residual}" --allowance 13 --allowance-rules 6,7,8 --allowance-denormal 3
                  RESULT_VARIABLE _rc OUTPUT_VARIABLE _out)
  message(STATUS "${_name}, tree with ports: ${_out}")
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "the tree with ports does not reproduce the generated tree's result on ${file}")
  endif()
  math(EXPR _ran "${_ran} + 1")
endforeach()
if(_ran EQUAL 0)
  message(STATUS "no snapshot file: skipped")
  cmake_language(EXIT 77)
endif()
