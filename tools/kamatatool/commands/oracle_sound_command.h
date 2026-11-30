#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// oracle-sound <trace.kosn> [--expect key=value]...: reads an oracle sound trace (docs/formats/ORACLE_SOUND.md) and prints its census: the batch's commands, the
// calls outside it, what the game reads back, the writes, the marks and the commonest shapes of a tick. Exit 0, 1 an expectation differs or a batch cannot be cut,
// 2 usage or file error.
int runOracleSound(std::span<const std::string_view> args);

}  // namespace kamata::tool
