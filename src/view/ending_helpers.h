#pragma once
// K8, the ending (docs/status/k8/ending.md): the addresses of the helpers the staff roll's screen calls (`DirectPacket` calls, `ints[0]`) and the two questions about them that the layer builder and the host ask.
// One owner for the fact, read by `ending_credits`' sides: the layer builder (render/menu), the host's picture fill (host/ending_picture_fill.h) and the tests.
#include <cstddef>
#include <cstdint>

namespace kamata::view::ending_helpers {

// The picture helper's call as the kit makes it: the picture's pack section in `extra[kSectionExtra]` and the game slot (of `kPictureSlots`, which `0x237ED8` sends a record's picture into) in `extra[kSlotExtra]`;
// the call draws when the alpha's low byte (the chip's FIX) is not zero (`pictureFix`: 0x7FFFFFFF is 0xFF, 0x80000000 is 0).
inline constexpr std::size_t kPictureSlots = 3, kSectionExtra = 0, kSlotExtra = 1;
constexpr std::uint32_t pictureFix(std::uint32_t alpha) { return alpha & 0xFFu; }

// The music the set-up `0x237D78` starts (stream id; archive entry `kEndingTrack - 1`), read by the host when the ending starts.
inline constexpr std::uint32_t kEndingTrack = 0x17;

// What draws: a picture of the roll (`0x238578`), the letterbox bars (`0x2389A0`, the wide ones `0x238E48`), and the cards' parts.
inline constexpr std::uint32_t kEndingPictureHelper = 0x238578, kEndingBarsHelper = 0x2389A0, kEndingWideBarsHelper = 0x238E48;
inline constexpr std::uint32_t kEndingFadeHelper = 0x2432F0, kEndingFirstCardHelper = 0x2460D0, kEndingSecondCardHelper = 0x246660, kEndingLettersHelper = 0x246A58, kEndingGlowHelper = 0x2465F8,
                               kEndingTickerHelper = 0x246C88, kEndingBeamsHelper = 0x2471D8;

// The helpers the layer builder draws from the cards' tables (the fade, the cards' parts, the ticker, the glow and the beams).
constexpr bool isCardHelper(std::uint32_t h) {
  return h == kEndingFadeHelper || h == kEndingFirstCardHelper || h == kEndingSecondCardHelper || h == kEndingLettersHelper || h == kEndingGlowHelper || h == kEndingTickerHelper || h == kEndingBeamsHelper;
}

// The helpers that draw nothing of their own: the parents of the calls above (the title cards `0x247100` and each card's `0x246E70`, `0x246F08`, `0x246FF0`; the staff roll `0x247690`), the names' (`0x247560`:
// its text calls draw) and a picture's expansion and send (`0x238890`, `0x21FD98`: the host decodes the pictures when the roll shows them).
inline constexpr std::uint32_t kEndingTitleCardsHelper = 0x247100, kEndingFirstCardParent = 0x246E70, kEndingSecondCardParent = 0x246F08, kEndingTableCardParent = 0x246FF0, kEndingRollHelper = 0x247690;
inline constexpr std::uint32_t kEndingNamesHelper = 0x247560, kEndingPictureExpandHelper = 0x238890, kEndingPictureSendHelper = 0x21FD98;
constexpr bool isParentHelper(std::uint32_t h) {
  switch (h) {
    case kEndingTitleCardsHelper: case kEndingFirstCardParent: case kEndingSecondCardParent: case kEndingTableCardParent: case kEndingRollHelper:   // the cards and the roll: their callees draw
    case kEndingNamesHelper:                                                                                                                            // the names: the text calls it makes draw
    case kEndingPictureExpandHelper: case kEndingPictureSendHelper:                                                                                    // a picture's expansion and its send to the chip
      return true;
    default: return false;
  }
}

}  // namespace kamata::view::ending_helpers
