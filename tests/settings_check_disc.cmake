# The settings menu's piece S0 over the user's own disc (docs/status/settings/s0.md): `kamatatool settings-check` checks which characters the menus' fonts and the information line's glyph sheet draw,
# then draws a mock settings page of our own labels (src/ui/pc_settings) through the menus' layer builder on the GPU. Asserts that every font the labels may use draws the capitals, the small letters (each unlike its
# capital), the digits and the punctuation of the labels; that the page draws with nothing left out; and the page's pixel hash (the same on two runs). Exit 77 (skipped) with no disc or no adapter.
#   -DTOOL=<kamatatool> -DWORK=<dir>
if(DEFINED ENV{KAMATA_DISC_FOLDER})
  set(_disc "$ENV{KAMATA_DISC_FOLDER}")
elseif(DEFINED ENV{KAMATA_DISC_CHD})
  set(_disc "$ENV{KAMATA_DISC_CHD}")
else()
  message(STATUS "no disc: skipped")
  cmake_language(EXIT 77)
endif()
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

# The page's pixel hash, 1280 by 720, on the adapter that made it (the menus' pictures are stored by hash the same way: docs/BASELINES.md).
set(_expected_hash "a96d95dddec914b1")

function(check_page run)
  execute_process(COMMAND "${TOOL}" settings-check "${_disc}" --fonts-out "${WORK}/fonts-${run}.md" --out "${WORK}/page-${run}.png" --size 1280x720
                  RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  message(STATUS "${_out}${_err}")
  if(_err MATCHES "no graphics device:")
    message(STATUS "no adapter could run the renderer: skipped")
    cmake_language(EXIT 77)
  endif()
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "kamatatool settings-check: exit ${_rc}")
  endif()
  if(NOT _out MATCHES "left out: 0 text runs without text, 0 sprites without a picture, 0 characters without a glyph")
    message(FATAL_ERROR "the mock page left something out")
  endif()
  if(_out MATCHES "page: primitive [0-9]+ not drawn")
    message(FATAL_ERROR "the mock page has a call the builder does not draw")
  endif()
  string(REGEX MATCH "pixel hash ([0-9a-f]+)" _m "${_out}")
  set(_hash_${run} "${CMAKE_MATCH_1}" PARENT_SCOPE)
  set(_table_${run} "${_out}" PARENT_SCOPE)
endfunction()

check_page(a)
check_page(b)
if(NOT _hash_a STREQUAL _hash_b)
  message(FATAL_ERROR "the page's pixel hash differs between two runs: ${_hash_a} and ${_hash_b}")
endif()
if(NOT _hash_a STREQUAL _expected_hash)
  message(FATAL_ERROR "the page's pixel hash is ${_hash_a}, expected ${_expected_hash}")
endif()

# The fonts that draw every checked character, small letters unlike capitals: the 17 below and the information line. Fonts 18 and 20 are the race's, whose picture depends on what the race loaded (here font 18 draws
# nothing and font 20 lacks the hyphen); fonts 9 and 12 have no picture in the menus' art.
foreach(_row 0 1 2 3 4 5 6 7 8 10 11 13 14 15 16 17 19 "info line")
  if(NOT _table_a MATCHES "\n\\| ${_row} \\| [0-9x]+ \\| [0-9]+ \\| 26/26 \\| 26/26 \\| 26/26 \\| `[^`]*` \\| `` \\|")
    message(FATAL_ERROR "font ${_row} does not draw every checked character with distinct small letters")
  endif()
endforeach()
message(STATUS "settings-check OK: page hash ${_hash_a}")
