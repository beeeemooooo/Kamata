#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// cinematic-run <disc> [--skip-at N] [--expect key=value]...: runs the cinematic's screen (ui::CinematicScreen) over the plan the disc's script, tables and camera tracks make, with the stream ready at its first poll and no pad,
// and prints the ticks the study measured (the set-up ticks counted from the game's 360), the camera's poses' orthonormality, the flash and the letterbox counts; `--skip-at N` presses Start at the game's tick N and prints
// where it ended. The conversion of what `assets` read into the screen's plan (`planOf`) is the host's in the game; here it is the tool's until the wiring (docs/behaviour/cinematic.md 3.4). Exit 0, 1 an expectation
// differs or the plan is refused, 2 usage or file error.
int runCinematicRun(std::span<const std::string_view> args);

}  // namespace kamata::tool
