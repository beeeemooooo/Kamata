#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// sound-survey <disc> [--expect key=value]...: parses every sound bank of the archive and decodes its samples (docs/formats/SOUND_BANK.md, SOUND_SAMPLE.md), and decodes
// every stream and clip (SOUND_STREAM.md); prints the counts of the entries by shape, the programs, tones and samples, the streams' and clips' counts, and the digests.
// Exit 0, 1 an expectation differs or an entry fails, 2 usage or file error.
int runSoundSurvey(std::span<const std::string_view> args);

}  // namespace kamata::tool
