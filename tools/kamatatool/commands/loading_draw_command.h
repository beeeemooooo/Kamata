#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// loading-draw <disc> --counter N --out <file.png> [--size WxH] [--adapter name] [--no-debug]: draws the "Now Loading" screen at the animation's counter N (1 to 144 of the first demo's load; 145 is the black set-up
// tick) on the GPU, the way the host does (the loading screen's facts, `render::buildLoadingDraw`, `render::ScreenPass`), and writes the picture as a PNG; the screen (`host::LoadingFlowScreen`, fed the
// executable's words) is stepped from its first tick with no Start. The oracle's frame of counter c is `t-(4457 + c).png` (docs/behaviour/loading-screen.md 7); `--size 597x448` is the size of those frames.
// Exit 0, 2 usage, file or device error.
int runLoadingDraw(std::span<const std::string_view> args);

}  // namespace kamata::tool
