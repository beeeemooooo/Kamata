#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// cinematic-draw <disc> [--out dir] [--expect key=value]...: reads the cinematic character's draw facts (docs/formats/CINEMATIC.md 7.7): the draw modes, each part's mode and the picture its texture register names in the
// pack's chains (sections 2 and 3), prints them with a digest of the pictures, and with --out writes every picture as an RGBA PNG (`chain<section>-<n>.png`). Exit 0, 1 an expectation differs or a part matches no picture,
// 2 usage or file error.
int runCinematicDraw(std::span<const std::string_view> args);

}  // namespace kamata::tool
