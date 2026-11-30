#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// `menu-draw <disc> --trace <menu.kmtr> --tick N --out <png> [--size WxH] [--adapter name] [--no-debug]`: draws the oracle's own calls of the game's tick N through the layer builder (render/menu) and the
// HUD's pass on the GPU, and writes the picture. A version 2 trace holds the bytes of the strings and the fills' rectangles; a version 1 trace does not, and those calls are left out. What is left out, and what the builder does not draw yet, is counted and printed. Exit 0, 2 usage or file error.
int runMenuTraceDraw(std::span<const std::string_view> args);

}  // namespace kamata::tool
