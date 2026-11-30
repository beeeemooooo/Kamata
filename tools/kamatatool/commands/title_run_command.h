#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// title-run <disc: CHD or folder> [--expect key=value]...: runs the title screen (src/ui/title) over the executable's words with no Start pressed and prints what it did: the screen tick (and the attract
// record: screen tick + 3517, measured) at which the running state begins, at which the leaving fade begins and at which the title ends, the exit it takes, and the four sprites' place in the 640 x 448 screen
// as the executable's table gives it. Exit 0, 1 an expectation differs, 2 usage or file error.
int runTitleRun(std::span<const std::string_view> args);

}  // namespace kamata::tool
