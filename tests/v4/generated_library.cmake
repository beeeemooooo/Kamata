# A ledger of generated functions made into a V0 reference library (the pattern of the race camera's block in tests/v4/CMakeLists.txt, as a function for the draw selection):
# every row of the ledger whose status is `v0` or `callee` is compiled in place from Fukami's generated output, and the registry answers the addresses a function resumes at.
#
#   kamata_v4_generated_library(<name> <ledger.tsv> <register function name>)
#
# makes the static library `kamata_v0_<name>` and the source `<binary dir>/<name>_registry.cpp`, which defines `kamata::v4::<register function>(PS2Runtime&)`. Only in the V0 presets
# (KAMATA_FUKAMI_DIR set). The ledger's columns: address, group, role, status, notes (tab separated).
function(kamata_v4_generated_library name ledger registerFunction)
  set(_gen "${KAMATA_FUKAMI_DIR}/generated/rr5/output")
  file(READ "${ledger}" _text)
  string(REPLACE ";" "," _text "${_text}")   # a semicolon in a role or a note must not split a row
  string(REGEX MATCHALL "\n[0-9a-f]+\t[^\t\n]*\t[^\t\n]*\t(v0|callee)\t" _rows "${_text}")
  set(_files "")
  set(_srcs "")
  foreach(row IN LISTS _rows)
    string(REGEX MATCH "[0-9a-f]+" _addr "${row}")
    kamata_tree_symbol(_symbol "${_addr}")
    list(APPEND _files "${_symbol}.cpp")
    list(APPEND _srcs "${_gen}/${_symbol}.cpp")
  endforeach()
  set(_registry "${CMAKE_CURRENT_BINARY_DIR}/${name}_registry.cpp")
  file(STRINGS "${_gen}/register_functions.cpp" _lines REGEX "registerFunction\\(0x[0-9a-f]+, sub_[0-9A-F]+_0x[0-9a-f]+\\)")
  set(_decls "")
  set(_regs "")
  set(_declared "")
  foreach(line IN LISTS _lines)
    string(REGEX MATCH "registerFunction\\(0x([0-9a-f]+), (sub_[0-9A-F]+_0x([0-9a-f]+))\\)" _m "${line}")
    set(_alias "${CMAKE_MATCH_1}")
    set(_function "${CMAKE_MATCH_2}")
    if("${_function}.cpp" IN_LIST _files)
      if(NOT _function IN_LIST _declared)
        string(APPEND _decls "void ${_function}(std::uint8_t*, R5900Context*, PS2Runtime*);\n")
        list(APPEND _declared "${_function}")
      endif()
      string(APPEND _regs "  runtime.registerFunction(0x${_alias}u, &${_function});\n")
    endif()
  endforeach()
  file(CONFIGURE OUTPUT "${_registry}" CONTENT
"// Generated at configure time from register_functions.cpp and ${ledger}. Do not edit.
#include <cstdint>
#include \"ps2_runtime.h\"

${_decls}
namespace kamata::v4 {
void ${registerFunction}(PS2Runtime& runtime) {
${_regs}}
}  // namespace kamata::v4
" @ONLY)
  set(_registry "${_registry}" PARENT_SCOPE)
  add_library(kamata_v0_${name} STATIC ${_srcs})
  target_include_directories(kamata_v0_${name} PRIVATE "${_gen}")
  target_link_libraries(kamata_v0_${name} PUBLIC kamata_v0_update_tree)
  kamata_v0_ee_setup(kamata_v0_${name})
endfunction()
