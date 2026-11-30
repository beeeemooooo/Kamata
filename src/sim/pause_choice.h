#pragma once
// The pause menu's result as the handler 0x212748 reads it (docs/behaviour/race-flow.md 1), the host's to give: a leaf header, so the host, the simulation and the replay share one type.
//
// `PauseChoice` is the menu's code, closed: None (the menu is up), Resume (code 0), Retire (2), Quit (4) and SoundPage (16: the menu is on its sound page; the handler's case 16, which the simulation answers on the first
// tick of a pause that shows it). A Resume carries the one word the handler reads at the resume besides the code: the menu's music word `0x1DC0040` (-1 none, 0 to 13), which the resume copies into the race's track
// `0x1DC0B74` when the pause showed the sound page (`Race::musicPause`: race_step_detail.h `stepPauseMusic`). `PauseInput` is the two together, which is what a tick is given and a replay's tick record holds in one byte
// (`encodePauseInput`: REPLAY.md 2.4). The deciding is the simulation's (`musicPause`, the game mode below 2), never the host's: the host says what the menu answered.
#include <cstdint>
#include <optional>

#include "core/contract.h"

namespace kamata::sim {

enum class PauseChoice : std::uint8_t { None, Resume, Retire, Quit, SoundPage };

inline constexpr std::int32_t kFirstMusicWord = -1, kLastMusicWord = 13;   // the menu's music word: -1 none, then the race tracks

constexpr bool isMusicWord(std::int32_t word) { return word >= kFirstMusicWord && word <= kLastMusicWord; }   // (a word that comes from disc data is checked with this, never handed to `resumeWithMusic`)

// The choice, and a Resume's word. The fields are private so that no other pair exists: a choice other than Resume never carries a word (`{Retire, word 5}` would encode as a Resume), and a word is always a track the game has.
// Made by `PauseInput(PauseChoice)` (no word), `resumeWithMusic` (a Resume with its word) and `decodePauseInput`. Compared as a pair (`==`), or by `choice()`.
class PauseInput {
 public:
  constexpr PauseInput() = default;
  constexpr PauseInput(PauseChoice c) : choice_(c) {}   // (implicit: a choice with no word is the common case)
  constexpr PauseChoice choice() const { return choice_; }
  // A Resume's: the word the menu holds; none when the host has no menu (the pads' derivation, a file that records no word): the track stays.
  constexpr std::optional<std::int32_t> musicWord() const { return word_; }
  bool operator==(const PauseInput&) const = default;
  // The trap the implicit conversion sets: `input == PauseChoice::Resume` would compile and be false for a Resume that carries a word. Compare `input.choice()` with a choice, or two inputs with each other.
  friend bool operator==(const PauseInput&, PauseChoice) = delete;
  friend bool operator==(PauseChoice, const PauseInput&) = delete;

 private:
  friend constexpr PauseInput resumeWithMusic(std::int32_t word);
  PauseChoice choice_ = PauseChoice::None;
  std::optional<std::int32_t> word_;
};

// A Resume that carries the menu's music word: a contract for the code that makes it (-1 to 13); a word read from the disc is `isMusicWord`-checked first.
constexpr PauseInput resumeWithMusic(std::int32_t word) {
  if (!isMusicWord(word)) core::contractViolation("the pause menu's music word is -1 to 13");
  PauseInput input(PauseChoice::Resume);
  input.word_ = word;
  return input;
}

// The replay's byte: the choice (0 to 4), or 32 + word + 1 for a Resume that carries its word.
inline constexpr std::uint8_t kResumeWithWordBase = 32;

constexpr std::uint8_t encodePauseInput(const PauseInput& input) {
  return input.musicWord() ? static_cast<std::uint8_t>(kResumeWithWordBase + (*input.musicWord() + 1)) : static_cast<std::uint8_t>(input.choice());
}

// The input a recorded byte names, or nothing for a byte that is none (the replay's tick record; as `decodePadSample` does for a pad record).
constexpr std::optional<PauseInput> decodePauseInput(std::uint8_t byte) {
  if (byte <= static_cast<std::uint8_t>(PauseChoice::SoundPage)) return PauseInput(static_cast<PauseChoice>(byte));
  const std::int32_t word = static_cast<std::int32_t>(byte) - kResumeWithWordBase - 1;
  if (isMusicWord(word)) return resumeWithMusic(word);
  return std::nullopt;
}

}  // namespace kamata::sim
