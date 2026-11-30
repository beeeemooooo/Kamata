#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// oracle-replay <ticks.kotk> <pad.jsonl> <out.krpl> [workload.txt]: turns the oracle's tick trace and Fukami's pad
// recording of the same run into a replay file (the pad map of docs/formats/ORACLE_TRACE.md). The optional bound
// workload supplies the pad state before the first admission. Exit 0 written, 2 usage or file error.
int runOracleReplay(std::span<const std::string_view> args);

}  // namespace kamata::tool
