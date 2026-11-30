#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// title-draw <disc> --field N --out <file.png> [--size WxH] [--adapter name] [--no-debug]: draws the title screen at the attract loop's field N (3517 on, the numbers of the oracle's frames) on the GPU,
// the way the host does (the title screen's facts, `render::buildTitleDraw`, `render::ScreenPass`), and writes the picture as a PNG; the screen (`host::TitleFlowScreen`, fed the executable's words) is
// stepped from its first tick with no Start. `--size 597x448` is the size of the oracle's frames. Exit 0, 2 usage, file or device error.
int runTitleDraw(std::span<const std::string_view> args);

}  // namespace kamata::tool
