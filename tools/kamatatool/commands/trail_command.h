#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// kamatatool trail compare <a.ktrl> <b.ktrl> [--names <map.txt>]: name the first divergence of two function-hash trails (V2).
int runTrail(std::span<const std::string_view> args);

}  // namespace kamata::tool
