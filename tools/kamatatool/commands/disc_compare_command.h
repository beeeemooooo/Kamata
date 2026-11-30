#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// disc-compare <disc a> <disc b> [file]...: reads the named files (with none named, every file of the first disc) from two discs,
// each a CHD or a folder, and says whether they hold the same bytes in both. Exit 0 the same, 1 different (the first difference is
// printed), 2 usage or a disc that cannot be opened.
int runDiscCompare(std::span<const std::string_view> args);

}  // namespace kamata::tool
