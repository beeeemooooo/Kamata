#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// `kamatatool results-shot`: the game's own results after a replay's race, drawn as the window draws them (K8 H4).
int runResultsShot(std::span<const std::string_view> args);

}  // namespace kamata::tool
