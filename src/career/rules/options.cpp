#include "career/rules/options.h"

namespace kamata::career {
namespace {

constexpr std::size_t kPadWordsAt = 0x28;  // the five words the pad set-up takes, in a controller block

std::uint32_t word_at(const PadConfig& block, std::size_t at) {
  return static_cast<std::uint32_t>(block[at]) | static_cast<std::uint32_t>(block[at + 1]) << 8 | static_cast<std::uint32_t>(block[at + 2]) << 16 |
         static_cast<std::uint32_t>(block[at + 3]) << 24;
}

}  // namespace

void set_default_options(Record& r, const OptionDefaults& d, const std::array<PadConfig, 2>& live_pad_configs) {
  r.option_word_a = d.option_word_a;
  r.option_word_b = d.option_word_b;
  r.sound_output_mode = d.sound_output_mode;
  r.volume_0 = d.volume_0;
  r.volume_1 = d.volume_1;
  r.volume_2 = d.volume_2;
  r.pad_config = live_pad_configs;
}

AppliedOptions applied_options(const Record& r) {
  AppliedOptions out;
  out.pad_configs = r.pad_config;
  for (std::size_t port = 0; port < 2; ++port)
    for (std::size_t k = 0; k < 5; ++k) out.pad_words[port][k] = word_at(r.pad_config[port], kPadWordsAt + 4 * k);
  out.level_0 = static_cast<std::uint8_t>(r.volume_0 + 1);
  out.level_1 = static_cast<std::uint8_t>(r.volume_1 + 1);
  out.level_2 = static_cast<std::uint8_t>(r.volume_2 + 1);
  out.stereo = 1 - static_cast<std::int32_t>(static_cast<std::int8_t>(r.sound_output_mode));  // the game reads the mode as a signed byte
  out.word_a = r.option_word_a;
  out.word_b = r.option_word_b;
  return out;
}

}  // namespace kamata::career
