#include "audio/pitch.h"

#include <algorithm>
#include <array>

namespace kamata::audio {
namespace {

constexpr std::int32_t kFineSteps = 128;   // a fine step is 1/128 semitone; the low byte of the game's note counts them, so it spans two semitones (playtest 5, 1)
constexpr std::uint16_t kMaxRatio = 0x3FFF;   // the highest ratio the game's voices reach (the driver's own ceiling)

// 32768 * 2^(k/12) for the twelve semitones of an octave, and 32768 * 2^(k/1536) for the 128 fine steps of a semitone, each rounded down (ours: the exact values of the two powers).
constexpr std::array<std::uint32_t, 12> kSemitone = {0x8000, 0x879c, 0x8fac, 0x9837, 0xa145, 0xaadc, 0xb504, 0xbfc8, 0xcb2f, 0xd744, 0xe411, 0xf1a1};
constexpr std::array<std::uint32_t, kFineSteps> kFine = {
    0x8000, 0x800e, 0x801d, 0x802c, 0x803b, 0x804a, 0x8058, 0x8067, 0x8076, 0x8085, 0x8094, 0x80a3, 0x80b1, 0x80c0, 0x80cf, 0x80de,
    0x80ed, 0x80fc, 0x810b, 0x811a, 0x8129, 0x8138, 0x8146, 0x8155, 0x8164, 0x8173, 0x8182, 0x8191, 0x81a0, 0x81af, 0x81be, 0x81cd,
    0x81dc, 0x81eb, 0x81fa, 0x8209, 0x8218, 0x8227, 0x8236, 0x8245, 0x8254, 0x8263, 0x8272, 0x8282, 0x8291, 0x82a0, 0x82af, 0x82be,
    0x82cd, 0x82dc, 0x82eb, 0x82fa, 0x830a, 0x8319, 0x8328, 0x8337, 0x8346, 0x8355, 0x8364, 0x8374, 0x8383, 0x8392, 0x83a1, 0x83b0,
    0x83c0, 0x83cf, 0x83de, 0x83ed, 0x83fd, 0x840c, 0x841b, 0x842a, 0x843a, 0x8449, 0x8458, 0x8468, 0x8477, 0x8486, 0x8495, 0x84a5,
    0x84b4, 0x84c3, 0x84d3, 0x84e2, 0x84f1, 0x8501, 0x8510, 0x8520, 0x852f, 0x853e, 0x854e, 0x855d, 0x856d, 0x857c, 0x858b, 0x859b,
    0x85aa, 0x85ba, 0x85c9, 0x85d9, 0x85e8, 0x85f8, 0x8607, 0x8617, 0x8626, 0x8636, 0x8645, 0x8655, 0x8664, 0x8674, 0x8683, 0x8693,
    0x86a2, 0x86b2, 0x86c1, 0x86d1, 0x86e0, 0x86f0, 0x8700, 0x870f, 0x871f, 0x872e, 0x873e, 0x874e, 0x875d, 0x876d, 0x877d, 0x878c,
};

}  // namespace

std::uint16_t pitchOfNote(std::uint8_t note, std::uint8_t fine, std::uint8_t centreNote, std::uint8_t centreFine) {
  const std::int32_t fineSum = fine + centreFine;   // 0 to 510 steps: it carries into the semitones
  const std::int32_t semitones = note + (fineSum / kFineSteps) - centreNote;
  std::int32_t octaves = semitones / 12;
  std::int32_t within = semitones % 12;
  if (within < 0) {
    within += 12;
    --octaves;
  }
  // The product of the two tables is the ratio with 14 fractional bits; 0x1000 has 12, so the shift is two more than the octaves below the centre.
  const std::int32_t shift = 2 - octaves;
  if (shift <= 0) return kMaxRatio;   // two octaves up and more
  if (shift > 31) return 0;
  const std::uint64_t product = (static_cast<std::uint64_t>(kSemitone[static_cast<std::size_t>(within)]) * kFine[static_cast<std::size_t>(fineSum % kFineSteps)]) >> 16;
  const std::uint64_t ratio = (product + (std::uint64_t{1} << (shift - 1))) >> shift;
  return static_cast<std::uint16_t>(std::min<std::uint64_t>(ratio, kMaxRatio));
}

std::uint16_t pitchRatio(const Pitch& pitch) {
  if (const auto* ratio = std::get_if<PitchRatio>(&pitch)) return ratio->value;
  const PitchNote& n = std::get<PitchNote>(pitch);
  return pitchOfNote(n.note, n.fine, n.centreNote, n.centreFine);
}

}  // namespace kamata::audio
