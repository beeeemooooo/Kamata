#pragma once
// The pictures-a-second a player asks for (kamata.ini `[display] rate`, `--rate`): the one place its spelling is read. Depends on nothing.
//   0         the display's refresh (the default)
//   60..1000  that many pictures a second on the program's own clock
//   uncapped  as fast as the machine draws, tearing allowed
// The simulation is 60 ticks a second whatever is chosen (docs/PLAN.md, "The tick stays fixed at 60"); the rate is how many pictures are drawn between them.
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace kamata::host {

enum class RateKind : std::uint8_t { Display, Fixed, Uncapped };

struct RateChoice {
  RateKind kind = RateKind::Display;
  std::uint32_t hertz = 0;   // Fixed only

  constexpr RateChoice() = default;
  // 0 is the display's, any other number a fixed rate (a number is not range-checked here: `readRate` is the one that reads a player's words).
  explicit constexpr RateChoice(std::uint32_t pictures) : kind(pictures == 0 ? RateKind::Display : RateKind::Fixed), hertz(pictures) {}
  static constexpr RateChoice uncapped() {
    RateChoice choice;
    choice.kind = RateKind::Uncapped;
    return choice;
  }
  constexpr bool isDisplay() const { return kind == RateKind::Display; }
  constexpr bool isFixed() const { return kind == RateKind::Fixed; }
  constexpr bool isUncapped() const { return kind == RateKind::Uncapped; }
  friend constexpr bool operator==(const RateChoice&, const RateChoice&) = default;
};

inline constexpr RateChoice kDefaultRate{};   // the display's
inline constexpr std::uint32_t kRateLowest = 60, kRateHighest = 1000;

// What a refused value is told.
inline constexpr std::string_view kRateProblem = "0 (the display's), a rate from 60 to 1000, or uncapped";

// Reads the value of `--rate` or of `rate =`: false for anything but the three spellings above, `rate` then unchanged. A rate is the digits alone ("144"), the word is any case ("Uncapped").
inline bool readRate(std::string_view text, RateChoice& rate) {
  constexpr std::string_view word = "uncapped";
  if (text.size() == word.size()) {
    bool same = true;
    for (std::size_t i = 0; i < word.size(); ++i) same = same && (text[i] | 0x20) == word[i];
    if (same) {
      rate = RateChoice::uncapped();
      return true;
    }
  }
  if (text.empty() || text.size() > 4) return false;
  std::uint32_t n = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') return false;
    n = n * 10 + static_cast<std::uint32_t>(c - '0');
  }
  if (n != 0 && (n < kRateLowest || n > kRateHighest)) return false;
  rate = RateChoice(n);
  return true;
}

}  // namespace kamata::host
