#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// menu-mode-picture <disc> --item N --frame F --out file.png [--raw]: decodes one mode picture of the carousel (docs/formats/MENU_ART.md 10) and writes it as a PNG, its palette read as the game stores it (`--raw`
// writes every pixel opaque, whatever its palette alpha; the default scales the game's alpha (0x80 opaque) to 8 bits). Exit 0, 2 usage or file error.
int runMenuModePicture(std::span<const std::string_view> args);

}  // namespace kamata::tool
