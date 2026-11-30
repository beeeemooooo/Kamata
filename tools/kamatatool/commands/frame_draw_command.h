#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// frame-draw <disc> --out <file.png> [--course N] [--adapter name] [--size WxH] [--yaw radians] [--eye x,y,z] [--section N] [--octant N] [--no-debug]: draws one frame
// of a course from the user's disc offscreen through the frontend and the executor (facts made by hand), reads it back, writes it as a PNG and prints its
// pixel hash. The D3D12 debug layer is on unless --no-debug.
int runFrameDraw(std::span<const std::string_view> args);

}  // namespace kamata::tool
