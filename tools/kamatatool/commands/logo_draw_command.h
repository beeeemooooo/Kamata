#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// logo-draw <disc> --field N --out <file.png> [--from F] [--size WxH] [--adapter name] [--no-debug]: draws the Namco logo at the attract loop's field N (30 to 360, the numbers of the oracle's frames) on
// the GPU, the way the host will (the logo screen's facts, `render::buildLogoDraw`, `render::LogoPass`), and writes the picture as a PNG; the logo screen (`ui::LogoScreen`, fed the dots of the file and the executable's words) is stepped from its first tick, and the fields from F (default N) to N (at least 30)
// are drawn in order so that the feedback has the field before it. `--size 597x448` is the size of the oracle's frames. Exit 0, 2 usage, file or device error.
int runLogoDraw(std::span<const std::string_view> args);

}  // namespace kamata::tool
