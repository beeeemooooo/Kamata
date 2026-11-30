// The pause menu's result and its byte (src/sim/pause_choice.h, docs/formats/REPLAY.md 2.4): the closed choices, a Resume that carries the menu's music word, and the codec at the replay's boundary.
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "check.h"
#include "sim/pause_choice.h"

using namespace kamata::sim;

int g_failures = 0;

// Whether `a == b` compiles (in a template, where a deleted or missing operator is a false and not an error).
template <class A, class B>
concept Comparable = requires(const A& a, const B& b) { a == b; };

int main() {
  // The choices are the bytes 0 to 4; a plain Resume is 1; a Resume with its word is 32 + word + 1 (word -1 to 13).
  for (std::uint8_t byte = 0; byte <= 4; ++byte) {
    const auto input = decodePauseInput(byte);
    CHECK(input && !input->musicWord() && encodePauseInput(*input) == byte && input->choice() == static_cast<PauseChoice>(byte));
  }
  CHECK(decodePauseInput(0)->choice() == PauseChoice::None && decodePauseInput(1)->choice() == PauseChoice::Resume && decodePauseInput(3)->choice() == PauseChoice::Quit && decodePauseInput(4)->choice() == PauseChoice::SoundPage);
  for (std::int32_t word = kFirstMusicWord; word <= kLastMusicWord; ++word) {
    const PauseInput input = resumeWithMusic(word);
    const std::uint8_t byte = encodePauseInput(input);
    CHECK(input.choice() == PauseChoice::Resume && input.musicWord() == word && byte == 32 + word + 1);
    const auto back = decodePauseInput(byte);
    CHECK(back && *back == input && back->musicWord() == word);
    CHECK(input != PauseInput(PauseChoice::Resume));   // a Resume that carries a word is not the plain one (as a pair)
  }
  // S4: the trap is closed: a comparison of an input with a bare choice does not compile (it would be false for a Resume that carries a word); `choice()` is what to compare.
  static_assert(!Comparable<PauseInput, PauseChoice> && !Comparable<PauseChoice, PauseInput> && Comparable<PauseInput, PauseInput> && Comparable<PauseChoice, PauseChoice>);
  // S2: no pair other than a plain choice or a Resume with its word can be made (the fields are private): a Retire with a word would encode as a Resume.
  static_assert(!std::is_constructible_v<PauseInput, PauseChoice, std::int32_t> && !std::is_aggregate_v<PauseInput>);
  // S3: the contract word range is what `isMusicWord` says (a word from disc data is checked with it before it reaches `resumeWithMusic`).
  CHECK(isMusicWord(-1) && isMusicWord(13) && !isMusicWord(-2) && !isMusicWord(14) && !isMusicWord(0x7FFFFFFF));
  // Every other byte is no input: the gap between the choices and the words, and everything past the last word.
  for (int byte = 5; byte < 32; ++byte) CHECK(!decodePauseInput(static_cast<std::uint8_t>(byte)));
  for (int byte = 32 + kLastMusicWord + 2; byte < 256; ++byte) CHECK(!decodePauseInput(static_cast<std::uint8_t>(byte)));
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("pause choice: all checks passed\n");
  return 0;
}
