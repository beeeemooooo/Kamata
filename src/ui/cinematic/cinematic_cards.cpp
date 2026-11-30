#include "ui/cinematic/cinematic_cards.h"

#include <bit>

#include "core/convert.h"
#include "core/trig.h"
#include "core/vec4.h"
#include "ui/cinematic/cinematic_card_draw.h"

namespace kamata::ui {
namespace {

using view::CinematicCardBlend;

float bitsToFloat(std::uint32_t bits) { return std::bit_cast<float>(bits); }

// A vector of four floats as the two 64-bit halves the code stores (the low word is the first lane).
core::Vec4 quad(std::uint64_t low, std::uint64_t high) {
  return {bitsToFloat(static_cast<std::uint32_t>(low)), bitsToFloat(static_cast<std::uint32_t>(low >> 32)), bitsToFloat(static_cast<std::uint32_t>(high)), bitsToFloat(static_cast<std::uint32_t>(high >> 32))};
}

// The turns and shifts of the grids' views that the backgrounds' functions build from immediates of their own code (a vector of four floats each: the x, y and z of the turn or the shift, and a 1.0). A card that moves its grid
// blends from the first to the second by its counter.
//  - card 1, `0x243A48`:
const core::Vec4 kCard1TurnFrom = quad(0xBE440EC73E7EDB6Full, 0x3F800000BE1CEAECull);
const core::Vec4 kCard1TurnTo = quad(0xBE440EC73E57B794ull, 0x3F800000BF131685ull);
const core::Vec4 kCard1ShiftFrom = quad(0x43520000C3700000ull, 0x3F800000430C0000ull);
const core::Vec4 kCard1ShiftTo = quad(0x438C000043C80000ull, 0x3F800000430C0000ull);
//  - card 2, `0x243BC8`:
const core::Vec4 kCard2TurnFrom = quad(0x3E95F2913E440EC7ull, 0x3F800000BEA6A872ull);
const core::Vec4 kCard2TurnTo = quad(0xBE32B8C23E440EC7ull, 0x3F800000BEA6A872ull);
const core::Vec4 kCard2ShiftFrom = quad(0xC220000042B40000ull, 0x3F80000042A00000ull);
const core::Vec4 kCard2ShiftTo = quad(0xC270000042B40000ull, 0x3F80000042200000ull);
//  - card 3, `0x243D48` (its shift is fixed):
const core::Vec4 kCard3TurnFrom = quad(0xBE57B794BC9BD868ull, 0x3F800000BEE18BFBull);
const core::Vec4 kCard3TurnTo = quad(0x3E7EDB6F3DEB32A1ull, 0x3F800000BEE18BFBull);
const core::Vec4 kCard3Shift = quad(0xC30C000042480000ull, 0x3F80000042C80000ull);
constexpr float kCard3GridScale = 1.5f;       // `0x243D48`'s immediate 0x3FC00000
constexpr float kCard4GridShiftZ = -300.0f;   // `0x244008`'s immediate 0xC3960000

// The scale of a card's pictures: `c * rise + 2.0` while `c` is under 40 and `(c - 40) * fall + 1.0` after it.
float pictureScale(std::int32_t c, const CinematicCardLook& look) { return c < 40 ? static_cast<float>(c) * look.rise + 2.0f : static_cast<float>(c - 40) * look.fall + 1.0f; }

// The pictures that come on in turn (`0x2443C0`): the card's counter rounded down to even, and the scale that grows with the counter.
void comingPictures(CardDraw& d, const CinematicCardTable& t, const CinematicCardLook& look, std::int32_t c, std::uint32_t colour) {
  d.pictures(static_cast<float>((c >> 1) << 1), static_cast<float>(c | 1) * look.growRate + 2.0f, t.coming, colour);
}

// ---- the five cards' backgrounds ----

void backgroundOfCard0(CardDraw& d, const CinematicCardTable& t, std::int32_t c) {   // `0x243918` and `0x243490`
  const CinematicCardWords& w = d.words();
  d.gradient(0x80301000u, 0x80F0C000u);
  const std::int32_t alpha = c < 40 ? (c << 5) / 40 + 0x60 : 0x80 - ((c - 40) * 0x60) / 0x50;
  d.grid(GridSetup{}, t.grid, static_cast<float>(c) * w.card0ScaleRate + 1.0f, w.card0Offset, c, (static_cast<std::uint32_t>(alpha) << 24) | 0x381400u);
  std::int32_t fade;
  if (c < 40) {
    fade = ((40 - c) * 0xCF) / 40 + 0x30;
  } else {
    fade = core::softFloatToInt32(core::gameSin(static_cast<float>(c - 40) * w.cosineRate) * 16.0f + 48.0f);
  }
  if (0 < fade) d.fade((static_cast<std::uint32_t>(fade) << 24) | 0x808080u);
}

void backgroundOfCard1(CardDraw& d, const CinematicCardTable& t, std::int32_t c) {   // `0x243A48`
  const CinematicCardWords& w = d.words();
  d.gradient(0x80040428u, 0x8020A0FFu);
  const float blend = static_cast<float>(c) * w.card1BlendRate;
  GridSetup setup;
  setup.rotation = core::blend(kCard1TurnFrom, kCard1TurnTo, blend);
  setup.translation = core::blend(kCard1ShiftFrom, kCard1ShiftTo, blend);
  d.grid(setup, t.grid, w.card1Scale, static_cast<float>((c * 0x39C) & 0xFFF) * w.card1OffsetRate, 0, 0x40041020u);
  d.fade(0x40808070u);
}

void backgroundOfCard2(CardDraw& d, const CinematicCardTable& t, std::int32_t c) {   // `0x243BC8`
  const CinematicCardWords& w = d.words();
  d.gradient(0x80301000u, 0x80F0C000u);
  const float blend = static_cast<float>(c) * w.card2BlendRate;
  GridSetup setup;
  setup.rotation = core::blend(kCard2TurnFrom, kCard2TurnTo, blend);
  setup.translation = core::blend(kCard2ShiftFrom, kCard2ShiftTo, blend);
  d.grid(setup, t.grid, w.card2Scale, static_cast<float>((c * 0x4F1) & 0xFFF) * w.card2OffsetRate, 0, 0x38401800u);
  d.fade(0x40808080u);
}

void backgroundOfCard3(CardDraw& d, const CinematicCardTable& t, std::int32_t c) {   // `0x243D48`
  const CinematicCardWords& w = d.words();
  d.gradient(0x80301000u, 0x80F0C000u);
  GridSetup setup;
  setup.rotation = core::blend(kCard3TurnFrom, kCard3TurnTo, static_cast<float>(c) * w.card3BlendRate);
  setup.translation = kCard3Shift;
  d.grid(setup, t.grid, kCard3GridScale, static_cast<float>((c * 0x428) & 0xFFF) * w.card3OffsetRate, 0, 0x40381400u);
  d.fade(0x40808080u);
}

void backgroundOfCard4(CardDraw& d, const CinematicCardTable& t, std::int32_t c) {   // `0x244008`
  const CinematicCardWords& w = d.words();
  if (c >= 40) {
    d.gradient(0x80000000u, 0x80000000u);
    return;
  }
  d.gradient(0x80020228u, 0x8018A8FFu);
  GridSetup setup;
  setup.translation = {0.0f, 0.0f, kCard4GridShiftZ, 1.0f};
  d.grid(setup, t.grid, static_cast<float>(c) * w.card4ScaleRate + 2.0f, w.card4Offset, 0, 0x60020C20u);
  d.fade(0x40808080u);
}

// ---- the five cards' pictures ----

// The pictures that settle once the counter is 40 or more (cards 0 to 3): the first as it is, the second fading out between 40 and 50 by `rate` over ten (the game draws it again, as the card's last colour).
void settle(CardDraw& d, const CinematicCardTable& t, std::int32_t c, float scale, std::int32_t rate, std::uint32_t lastColour) {
  const std::int32_t alpha = c < 0x32 ? ((0x32 - c) * rate) / 10 : 0;
  d.picture(scale, t.settled[0], 0x80808080u);
  d.picture(scale, t.settled[1], (static_cast<std::uint32_t>(alpha) << 24) | 0x808080u);
  d.picture(scale, t.settled[1], lastColour);
}

std::int32_t flyShift(float scale, std::int32_t c, std::int32_t numerator) { return core::softFloatToInt32(scale * static_cast<float>(((0x27 - c) * numerator) / 0x17)); }
bool flying(std::int32_t c) { return c >= 16 && c < 40; }   // the code's `c - 0x10 < 0x18` as an unsigned compare

void picturesOfCard0(CardDraw& d, const CinematicCardTable& t, std::int32_t c) {   // `0x244750`
  const CinematicCardLook& look = d.words().looks[0];
  const float scale = pictureScale(c, look);
  if (c < 40) comingPictures(d, t, look, c, 0x70702800u);
  if (flying(c)) {
    const std::int32_t shift = flyShift(scale, c, 0xAC0);
    const std::uint32_t colour = (static_cast<std::uint32_t>(c < 0x14 ? c * 0x10 - 0xC0 : 0x80) << 24) | 0x703000u;
    d.picture(scale, t.flying[0], colour, -shift);
    d.picture(scale, t.flying[0], colour, shift);
  }
  if (c >= 40) settle(d, t, c, scale, 0x80, 0x40808080u);
}

void picturesOfCard1(CardDraw& d, const CinematicCardTable& t, std::int32_t c) {   // `0x244A08`
  const CinematicCardLook& look = d.words().looks[1];
  const float scale = pictureScale(c, look);
  if (c < 40) comingPictures(d, t, look, c, 0x70003070u);
  if (flying(c)) {
    const std::int32_t shift = flyShift(scale, c, 0x780);
    const std::uint32_t colour = (static_cast<std::uint32_t>(c < 0x14 ? (c - 0xC) * 0xE : 0x70) << 24) | 0x2860u;
    d.picture(scale, t.flying[0], colour, shift);
    d.picture(scale, t.flying[0], colour, -shift);
    d.picture(scale, t.flying[1], colour, shift);
    d.picture(scale, t.flying[1], colour, -shift);
  }
  if (c >= 40) settle(d, t, c, scale, 0x80, 0x70808080u);
}

void picturesOfCard2(CardDraw& d, const CinematicCardTable& t, std::int32_t c) {   // `0x244D00`
  const CinematicCardLook& look = d.words().looks[2];
  const float scale = pictureScale(c, look);
  if (c < 40) comingPictures(d, t, look, c, 0x70702800u);
  if (flying(c)) {
    const std::int32_t shift = flyShift(scale, c, 0xB40);
    const std::uint32_t colour = (static_cast<std::uint32_t>(c < 0x14 ? c * 0x10 - 0xC0 : 0x80) << 24) | 0x703000u;
    d.picture(scale, t.flying[0], colour, shift);
    d.picture(scale, t.flying[0], colour, -shift);
  }
  if (c >= 40) settle(d, t, c, scale, 0xC0, 0x70808080u);
}

void picturesOfCard3(CardDraw& d, const CinematicCardTable& t, std::int32_t c) {   // `0x244FB8`
  const CinematicCardLook& look = d.words().looks[3];
  const float scale = pictureScale(c, look);
  if (c < 40) comingPictures(d, t, look, c, 0x70702800u);
  if (flying(c)) {
    const std::int32_t shift = flyShift(scale, c, 0x640);
    const std::uint32_t colour = (static_cast<std::uint32_t>(c < 0x14 ? c * 0x10 - 0xC0 : 0x80) << 24) | 0x703000u;
    d.picture(scale, t.flying[0], colour, shift);
    d.picture(scale, t.flying[0], colour, -shift);
    d.picture(scale, t.flying[1], colour, shift);
    d.picture(scale, t.flying[1], colour, -shift);
  }
  if (c >= 40) settle(d, t, c, scale, 0x80, 0x70808080u);
}

// Card 4 settles three: the picture that blends normally, the first, and the one with the wave.
constexpr std::size_t kCard4Blended = 0, kCard4First = 1, kCard4Wave = 2;

void picturesOfCard4(CardDraw& d, const CinematicCardTable& t, std::int32_t c) {   // `0x2452B0`
  const CinematicCardWords& w = d.words();
  const CinematicCardLook& look = w.looks[4];
  const float scale = pictureScale(c, look);
  if (c < 40) comingPictures(d, t, look, c, 0x70003070u);
  if (flying(c)) {
    const std::int32_t shift = core::softFloatToInt32(scale * static_cast<float>((0x27 - c) * 0x80));
    const std::uint32_t colour = (static_cast<std::uint32_t>(c < 0x14 ? (c - 0xC) * 0xC : 0x60) << 24) | 0x2070u;
    d.picture(scale, t.flying[0], colour, shift);
    d.picture(scale, t.flying[0], colour, -shift);
  }
  if (c < 40) return;
  d.picture(scale, t.settled[kCard4First], 0x80808080u);
  if (c < 0x68) {   // the game sets the normal blend for this one picture and leaves it set for the rest of the tick when the counter is above 0x47
    d.setBlend(CinematicCardBlend::Normal);
    d.picture(scale, t.settled[kCard4Blended], c > 0x47 ? (static_cast<std::uint32_t>(0x68 - c) * 0x4000000u) | 0x808080u : 0x80808080u);
  }
  if (c <= 0x47) {
    d.setBlend(CinematicCardBlend::Additive);
    const float wave = core::gameSin(static_cast<float>(((c >> 1) * 2) - 0x28) * w.waveRate);
    const std::int32_t level = (0x48 - c) * 0x30;
    const float height = (1.0f - wave) * 12.0f + w.waveHeightBase;
    const std::uint32_t colour = (static_cast<std::uint32_t>(((level >> 5) + 0x70) / 2) << 24) | 0x808080u;
    d.picture(scale + w.waveScaleExtra, height * w.waveHeightScale, t.settled[kCard4Wave], colour, 0, 0);
    d.picture(scale + 10.0f, height, t.settled[kCard4Wave], colour, 0, 0);
  }
}

}  // namespace

bool cinematicCardTablesComplete(const CinematicCardsPlan& plan, std::uint32_t card) {
  if (card >= kCinematicCards) return false;
  const CinematicCardTable& t = plan.tables[card];
  const std::size_t flyingNeeded = (card == 1 || card == 3) ? 2 : 1;   // the cards that mirror two pictures
  const std::size_t settledNeeded = card == 4 ? 3 : 2;
  return !t.coming.empty() && t.flying.size() >= flyingNeeded && t.settled.size() >= settledNeeded;
}

std::vector<view::CinematicCardPrimitive> cinematicCard(const CinematicCardsPlan& plan, std::uint32_t card, std::uint32_t counter, std::uint32_t fieldOffset) {
  CardDraw d(plan.words, fieldOffset);
  const std::int32_t c = static_cast<std::int32_t>(counter);
  const CinematicCardTable& t = plan.tables[card < kCinematicCards ? card : kCinematicCards - 1];
  switch (card) {
    case 0:
      backgroundOfCard0(d, t, c);
      d.bars(4, 0x30B0B0B0u);
      picturesOfCard0(d, t, c);
      break;
    case 1:
      backgroundOfCard1(d, t, c);
      d.bars(3, 0x30C0C0C0u);
      picturesOfCard1(d, t, c);
      break;
    case 2:
      backgroundOfCard2(d, t, c);
      d.bars(3, 0x30C0C0C0u);
      picturesOfCard2(d, t, c);
      break;
    case 3:
      backgroundOfCard3(d, t, c);
      d.bars(4, 0x30B0B0B0u);
      picturesOfCard3(d, t, c);
      break;
    default:
      backgroundOfCard4(d, t, c);
      d.bars(3, 0x30C0C0C0u);
      picturesOfCard4(d, t, c);
      break;
  }
  return d.take();
}

}  // namespace kamata::ui
