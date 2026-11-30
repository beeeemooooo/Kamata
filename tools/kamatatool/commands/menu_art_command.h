#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// menu-art <disc> [--trace menu.kmtr] [--out folder] [--expect key=value]...: reads what the menus keep as data (sprite table, fonts, colour table, layout and letters; docs/formats/MENU_ART.md)
// and prints the counts and a digest. Exit 0, 1 an expectation differs, 2 usage or file error.
int runMenuArt(std::span<const std::string_view> args);

}  // namespace kamata::tool
