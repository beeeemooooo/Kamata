#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// logo-run <disc: CHD or folder> [--expect key=value]...: runs the logo screen (src/ui/logo) over the user's own logo file and executable words and prints what it did: the phases' lengths,
// the attract tick (the game's numbering: the set-up is tick 31) at which each group of dots starts, the settled dots' extent in screen pixels, and the level the fade leaves "PRODUCED BY" at in the
// oracle's fields (the oracle's field is the attract tick plus 3, measured: docs/behaviour/logo-screen.md 8). Exit 0, 1 an expectation differs, 2 usage or file error.
int runLogoRun(std::span<const std::string_view> args);

}  // namespace kamata::tool
