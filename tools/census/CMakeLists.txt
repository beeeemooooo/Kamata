# Float census: the rule helpers of plan 6.1 and their counting variants.
# Bring-up tooling for the oracle and the V0 harness; not part of kamata.
add_library(kamata_census STATIC census.cpp)
target_include_directories(kamata_census PUBLIC ${CMAKE_SOURCE_DIR}/tools)
kamata_sim_target(kamata_census)
kamata_warnings(kamata_census)
kamata_sanitize(kamata_census)

# The oracle trace's digest and difference tools (K3 R0, docs/research/k3-r0-census.md): the census's draw study reads traces through
# the one checked reader of `tools/oracle_import` (D70), like the lockstep tests.
foreach(tool trace_digest trace_diff)
  add_executable(kamata_${tool} ${tool}.cpp)
  target_link_libraries(kamata_${tool} PRIVATE kamata_oracle_import kamata_core)
  kamata_sim_target(kamata_${tool})
  kamata_warnings(kamata_${tool})
  kamata_sanitize(kamata_${tool})
endforeach()
