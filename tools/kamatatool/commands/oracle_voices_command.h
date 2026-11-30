#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// oracle-voices <trace.kosn> [--offset-ticks N] [--window-ticks N] [--match <starts.tsv>]: reads an oracle sound trace, follows the key-on and key-off of the 48 voices in each tick's batch, and for each window of
// the V6 comparison (docs/behaviour/audio-compare.md 3.1; Kamata's tick 0 is the trace's row N, default 2512) says how many voices other than the three stream voices (45 to 47) are keyed on
// at most: a window with none is **music-only** (a voice keyed on and never keyed off, a one-shot, is counted as on to the end: the choice errs towards fewer windows). Prints the list. Exit 0,
// 2 usage or file error. With `--match` (the TSV `kamatatool sound-render --replay ... --starts` writes) it also counts the oracle's voice starts after tick 2 that no Kamata start matches (within one
// tick, both levels within a tenth; one rule) and lists them.
int runOracleVoices(std::span<const std::string_view> args);

}  // namespace kamata::tool
