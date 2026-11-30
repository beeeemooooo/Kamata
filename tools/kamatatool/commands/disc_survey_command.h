#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// disc-survey <disc> [--threads N] [--expect key=value]...: reads every entry of R5.ALL from a disc (a CHD or a folder), unpacks
// the compressed ones and prints the counts and the digest. Each --expect names a count (entries, located, compressed, decoded,
// readable) or the digest and fails the run when it differs. Exit 0 all well, 1 a problem or an unmet expectation, 2 usage or
// a disc that cannot be opened.
int runDiscSurvey(std::span<const std::string_view> args);

}  // namespace kamata::tool
