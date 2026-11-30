#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// sound-render <disc> <script> <out.wav>: reads a script of timed mixer commands (commands/sound_script.h), decodes the sound banks it names from the disc (a CHD or a folder),
// renders it through `audio::Mixer` at 800 frames a tick and writes a 16-bit stereo 48 kHz WAV; prints the FNV-1a 64 of all the samples, the ticks and frames made, and the
// commands the mixer ignored. Exit 0, 2 usage, file or script error. With `--replay` in second place it is the race's sound instead (sound_race_render_command.h).
int runSoundRender(std::span<const std::string_view> args);

}  // namespace kamata::tool
