#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// sound-compare <kamata.wav> <oracle.wav> (--ticks-tsv F | --oracle-ticks N) [--offset-ticks N] [--window-ticks N] [--windows A-B]: the measure of docs/behaviour/audio-compare.md over two
// WAV files: the time base, the lag of each window, the levels (whole band and octave bands, left and right apart), the bar's verdict and the worst windows. Exit 0 the bar holds, 1 it does
// not, 2 usage or file error.
int runSoundCompare(std::span<const std::string_view> args);

}  // namespace kamata::tool
