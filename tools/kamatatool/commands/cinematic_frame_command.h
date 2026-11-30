#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// cinematic-frame <disc> --tick N --out <file.png> [--from F] [--out-dir <dir>] [--size WxH] [--adapter name] [--no-debug]: draws the opening cinematic's picture at the game's tick N (360 is the set-up's first tick, 366 the script's, 3515 the End step) on
// the GPU, the way the flow does (the plan, the screen, the city's scene `host::CinematicScene`, the recorder, the bars and the flash in the 2D layer), and writes it as a PNG. The screen is stepped from its first tick with no
// Start and the library's random stream from 0. `--size 597x448` is the oracle's frames (the attract loop's tick N is the record N + 1). A tick with no 3D scene (a pre-roll tick, a card, the set-up) is black. The picture is drawn
// without the temporal resolve. `--from F --out-dir <dir>` writes every tick from F to N as `<dir>/k-<tick>.png` (the range's per-field comparison). Exit 0, 2 usage, a refusal of the plan, the city or the tick, a file or a device error.
int runCinematicFrame(std::span<const std::string_view> args);

}  // namespace kamata::tool
