#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// logo-art <disc> [--out folder] [--expect key=value]...: reads the Namco logo's entry (docs/formats/LOGO.md) and prints what it holds: the points by group, the model's parts, blocks, vertices and
// triangles, the pictures, and a digest; with --out writes the wordmark as the game draws it at the end (red dots on black, 640 x 448) and each picture as a PNG. Exit 0, 1 an expectation differs,
// 2 usage or file error.
int runLogoArt(std::span<const std::string_view> args);

}  // namespace kamata::tool
