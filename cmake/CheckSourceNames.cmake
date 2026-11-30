# Run with: cmake -DKAMATA_SOURCE_DIR=<repo> -P CheckSourceNames.cmake
# Local stand-in for the CI check of plan section 5 ("PCSX2 audit"): fails when
# code that would ship names PCSX2 or carries its class names. docs/ is not
# scanned (it may discuss PCSX2); neither are local/, build output, .git and
# .claude. Add -DSELFTEST=ON -DTEST_TMP=<scratch dir> to prove the check can fail.
#
# The terms are matched case-insensitively. They are PCSX2's name and the names
# of its GS, VU and GPU-device layers that the audit found in Fukami's GS-X
# (docs/research/gsx-import-audit.md).

# The list lives in forbidden_names.txt, beside this file: the built binary's check (scripts/check_release_binary.py) reads the same file.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/forbidden_names.txt" _terms REGEX "^[^#]")
list(FILTER _terms EXCLUDE REGEX "^[ \t]*$")
if(NOT _terms)
  message(FATAL_ERROR "No terms read from cmake/forbidden_names.txt")
endif()

if(SELFTEST)
  # The scratch tree lives outside the source tree, so a leftover from an
  # interrupted run cannot fail the real check and parallel runs do not race.
  if(NOT TEST_TMP)
    message(FATAL_ERROR "SELFTEST needs -DTEST_TMP=<scratch directory outside the source tree>")
  endif()
  set(_tmp "${TEST_TMP}")
  file(REMOVE_RECURSE "${_tmp}")
  foreach(term IN LISTS _terms)
    file(REMOVE_RECURSE "${_tmp}")
    file(WRITE "${_tmp}/src/x.cpp" "// planted: ${term}\n")
    execute_process(COMMAND ${CMAKE_COMMAND} -DKAMATA_SOURCE_DIR=${_tmp} -P ${CMAKE_CURRENT_LIST_FILE}
                    RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
    if(rc EQUAL 0)
      file(REMOVE_RECURSE "${_tmp}")
      message(FATAL_ERROR "Check accepted the term '${term}'")
    endif()
  endforeach()
  file(REMOVE_RECURSE "${_tmp}")
  file(WRITE "${_tmp}/src/ok.cpp" "// nothing to see here\nint main() { return 0; }\n")
  execute_process(COMMAND ${CMAKE_COMMAND} -DKAMATA_SOURCE_DIR=${_tmp} -P ${CMAKE_CURRENT_LIST_FILE}
                  RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
  file(REMOVE_RECURSE "${_tmp}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "Check rejected a clean tree")
  endif()
  message(STATUS "PCSX2 check self-test OK")
  return()
endif()

if(NOT KAMATA_SOURCE_DIR)
  message(FATAL_ERROR "KAMATA_SOURCE_DIR not set")
endif()
# A relative path made the globs below return nothing and the check pass over 0 files.
get_filename_component(KAMATA_SOURCE_DIR "${KAMATA_SOURCE_DIR}" ABSOLUTE)

set(_roots src tests tools scripts cmake third_party shaders)
set(_files "")
foreach(r IN LISTS _roots)
  if(IS_DIRECTORY ${KAMATA_SOURCE_DIR}/${r})
    file(GLOB_RECURSE _g RELATIVE ${KAMATA_SOURCE_DIR} ${KAMATA_SOURCE_DIR}/${r}/*)
    list(APPEND _files ${_g})
  endif()
endforeach()
file(GLOB _rootfiles RELATIVE ${KAMATA_SOURCE_DIR} ${KAMATA_SOURCE_DIR}/CMakeLists.txt ${KAMATA_SOURCE_DIR}/CMakePresets.json)
list(APPEND _files ${_rootfiles})

set(_bad "")
set(_n 0)
foreach(f IN LISTS _files)
  # This script and the provenance file legitimately name what they forbid.
  if(f STREQUAL "cmake/CheckSourceNames.cmake" OR f STREQUAL "cmake/forbidden_names.txt" OR f STREQUAL "third_party/PROVENANCE.md")
    continue()
  endif()
  # tools/study holds the research scripts that read Fukami's tree and name
  # PCSX2 on purpose; none of it is built into the program.
  if(f MATCHES "^tools/study/")
    continue()
  endif()
  if(f MATCHES "\\.(png|jpg|bin|lib|dll|exe|obj|pdb|zip|gz|7z)$")
    continue()
  endif()
  file(READ ${KAMATA_SOURCE_DIR}/${f} _text)
  string(TOLOWER "${_text}" _lower)
  math(EXPR _n "${_n} + 1")
  foreach(term IN LISTS _terms)
    string(FIND "${_lower}" "${term}" _pos)
    if(NOT _pos EQUAL -1)
      list(APPEND _bad "${f}: contains '${term}'")
      break()
    endif()
  endforeach()
endforeach()

if(_n EQUAL 0)
  message(FATAL_ERROR "No files scanned under ${KAMATA_SOURCE_DIR}: wrong KAMATA_SOURCE_DIR?")
endif()

if(_bad)
  string(REPLACE ";" "\n  " _msg "${_bad}")
  message(FATAL_ERROR "PCSX2 names in shipping code:\n  ${_msg}")
endif()
message(STATUS "No PCSX2 names (${_n} files scanned)")
