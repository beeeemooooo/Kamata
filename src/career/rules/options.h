#pragma once
// The options in the record (rule RL05's pure parts; the game's `0x27A1A8` and `0x24D6B8`). The record keeps the controller configuration of both pads, two
// option words, the sound output mode and three sound levels (SAVE.md 4.2). `set_default_options` makes the record hold the defaults, `applied_options`
// says what the game then hands to its pad and sound set-up when the record is loaded or the options are left. The defaults' values are data the host gives
// (read from the user's executable at load or taken from its settings); nothing here knows them.
#include <array>
#include <cstdint>

#include "career/record.h"

namespace kamata::career {

struct OptionDefaults {
  std::uint32_t option_word_a = 0;
  std::uint32_t option_word_b = 0;
  std::uint8_t sound_output_mode = 0;
  std::uint8_t volume_0 = 0;
  std::uint8_t volume_1 = 0;
  std::uint8_t volume_2 = 0;
};

// Writes the defaults into the record's option fields and copies the two controller configurations the machine holds now (`live_pad_configs`) into it.
void set_default_options(Record& record, const OptionDefaults& defaults, const std::array<PadConfig, 2>& live_pad_configs);

// What the options become in the machine: the configurations of both pads and the five words each hands to the pad set-up (the u32 at +0x28 to +0x38 of
// its block, in that order), the three sound levels (the volume fields plus one, as bytes), the stereo choice (1 when the output mode is 0), and the
// two words that go to the game's option variables.
struct AppliedOptions {
  std::array<PadConfig, 2> pad_configs{};
  std::array<std::array<std::uint32_t, 5>, 2> pad_words{};
  std::uint8_t level_0 = 0, level_1 = 0, level_2 = 0;  // the volume byte plus one, as an unsigned byte (127 gives 128)
  std::int32_t stereo = 0;
  std::uint32_t word_a = 0;  // goes to the variable the game reads `option_word_a` into
  std::uint32_t word_b = 0;
};

AppliedOptions applied_options(const Record& record);

}  // namespace kamata::career
