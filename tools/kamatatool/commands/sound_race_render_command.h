#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// sound-render <disc> --replay <file.krpl> <out.wav> [--levels]: runs the race of a replay from the disc through the simulation, the sound adapter and the mixer (the sound of the
// `kamata --race` run, with no frames built), 800 frames a tick, and writes the mix as a 16-bit stereo 48 kHz WAV (docs/behaviour/audio-compare.md 1.2). Prints the ticks, the replay and audio
// hashes, the peak and the RMS level, and with --levels the RMS of every second (60 ticks). Exit 0, 2 usage, file, load or refusal.
int runSoundRaceRender(std::span<const std::string_view> args);

}  // namespace kamata::tool
