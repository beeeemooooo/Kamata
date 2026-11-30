#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// hud-art <disc> [--kind N] [--out folder] [--expect key=value]...: for each HUD kind (or the one asked) composes its files into two sets of image memories (filled with 0 and
// with 0xFF), reads the texture of every sprite of the executable's table and counts a sprite as written when the texels of its first cell and its palette read the same from
// both (docs/formats/HUD.md 3). Prints the counts and a digest of the written cells; with --out writes each sheet as a PNG for looking at. Exit 0, 1 an expectation
// differs, 2 usage or file error (or a PNG that could not be written).
int runHudArt(std::span<const std::string_view> args);

}  // namespace kamata::tool
