#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// demo-draw <disc> --tick N --out <file.png> [--demo N] [--size WxH] [--adapter name] [--no-debug]: draws the demo race of the attract loop at its tick N (0 to 7,199) on the GPU, the way the flow does (the demo race of
// `host::prepareDemoRace`, its camera, the fades, the frame builder and the recorder of its scene), and writes the picture as a PNG: the race is stepped from its first tick with no Start, and the library's random
// state it starts from is the flow's own. `--size 597x448` is the size of the oracle's frames (the attract loop's tick 4602 + N is its record). The picture is drawn without the temporal resolve. `--demo N` (1 to 7) is the N-th demo of the selector (D812; the oracle's four are 1 to 4); the first is the default. Exit 0, 2 usage, a refusal of the demo, file or device error.
int runDemoDraw(std::span<const std::string_view> args);

}  // namespace kamata::tool
