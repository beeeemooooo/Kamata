# The name of the generated function of an address: the recompiler's symbol and file stem `sub_00<UPPER>_0x<lower>` (tests/v0 compiles the files, tests/v1 aliases the
# symbols). One rule for the build; tools/study/ledger/seed_ledger.py writes the same name and is not part of it.
#   kamata_tree_symbol(<out variable> <address in lower-case hex, no prefix>)
function(kamata_tree_symbol out address)
  string(TOUPPER "${address}" _upper)
  set(${out} "sub_00${_upper}_0x${address}" PARENT_SCOPE)
endfunction()

# The oracle's tree snapshots of the given recordings, under the oracle checkout `KAMATA_ORACLE_DIR` (empty list when it is not set: the tests that read them skip).
#   kamata_oracle_tree_files(<out variable> <recording>...)      a recording is a directory of oracle-out, e.g. tree-r2b-2900
function(kamata_oracle_tree_files out)
  set(_files "")
  if(KAMATA_ORACLE_DIR)
    foreach(recording IN LISTS ARGN)
      list(APPEND _files "${KAMATA_ORACLE_DIR}/local/oracle-out/${recording}/tree.kotr")
    endforeach()
  endif()
  set(${out} "${_files}" PARENT_SCOPE)
endfunction()
