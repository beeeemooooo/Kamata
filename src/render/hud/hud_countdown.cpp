#include "render/hud/hud_countdown.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

#include "render/hud/hud_fade.h"

namespace kamata::render::hud {
namespace {

constexpr std::int32_t kDigitsEnd = 0xD2;                // from this clock the string is GO
constexpr std::int32_t kRingBuildEnd = 0xAB;             // the ring builds up before this clock and fades and shrinks from it
constexpr std::int32_t kDashes = 25, kRingRadius = 80;
// The colour table words the countdown's three layers read (the original copies them to its stack with `0x257EB0`, takes alpha off them with `0x257F00` and draws, then puts them back): the
// shadow, the grey and the light layer. Their alpha before a fade is [observed in the oracle's stream, the ring's first dash]: the shadow's 0x26 less 19 is 19, the grey's 0x80 less 64 is 64.
constexpr std::uint32_t kShadowWord = 0x6D, kGreyWord = 0x6E, kLightWord = 0x6F;
constexpr std::uint32_t kShadowAlpha = 0x26;
constexpr std::int32_t kShadowLevel = 0x26;              // the amplitude of the shadow's fade; the others' is `kFullAmplitude`
constexpr float kLayerOffset[3][2] = {{0.0f, 0.0f}, {2.0f, 2.0f}, {8.0f, 6.0f}};   // the grey layer 2 across and down from the light, the shadow 8 and 6
constexpr float kDigitX = 314.0f, kOneX = 310.0f, kY = 220.0f;
constexpr std::int32_t kDigitRise = 0x14, kDigitHold = 0x1E, kDigitEnd = 0x2F, kDigitPeriod = 0x3C, kDigitPhase = 0x2D;   // a digit's fade, within its second
constexpr std::int32_t kDigitTurnXLength = 0x14, kDigitTurnXAmplitude = 10, kDigitTurnYLength = 0x14, kDigitTurnYAmplitude = 0x5A;
constexpr std::int32_t kGoRise = 0x19, kGoHold = 0x23, kGoEnd = 0x48;
constexpr std::int32_t kGoGrowLength = 0x19, kGoGrowAmplitude = 10, kGoShrinkStart = 0x10E, kGoShrinkLength = 0xC;   // the scale's two ramps
constexpr std::int32_t kGoTurnStart = 0x10B, kGoTurnLength = 0xC, kGoTurnAmplitude = 0x3C;
// The ring while it builds up (the clock under 0xAB): the clock's second is `(clock - 10) % 0x3C`; a dash waits two ticks more than the one before it; from the second's 0x38 on, all fade over 4 ticks.
constexpr std::int32_t kRingPeriod = 0x3C, kRingPhase = 10, kRingFadeOrigin = 0x37, kRingFadeFromSecond = 0x38, kRingFadeLength = 4, kRingStagger = 2;
constexpr std::int32_t kRingBeginShadow = 0x13, kRingBeginLayer = 0x40;   // what a dash's first tick takes off its words' alpha
constexpr std::int32_t kRingOutStart = 0xBE, kRingOutLength = 0x28;       // the second branch's fade
constexpr std::int32_t kRingShrinkStart = 0xD2, kRingShrinkLength = 0x14;

// What a call's fade takes off the alpha of each of the three words (`0x257F00`'s argument: `trunc(level - ramp)`).
struct Fades {
  std::int32_t shadow = 0, grey = 0, light = 0;
};

std::array<ColourRef, 3> ringLayers(const Fades& fades) {
  return {table(kShadowWord, takeAlpha(kShadowAlpha, fades.shadow)), table(kGreyWord, takeAlpha(kFullAlpha, fades.grey)), table(kLightWord, takeAlpha(kFullAlpha, fades.light))};
}

// The word layer `layer` of a numeral or GO call reads (0 the light one, which is drawn first, then the grey, then the shadow), with `away` taken off its alpha.
ColourRef numeralColour(std::int32_t layer, std::int32_t away) {
  switch (layer) {
    case 0: return table(kLightWord, takeAlpha(kFullAlpha, away));
    case 1: return table(kGreyWord, takeAlpha(kFullAlpha, away));
    default: return table(kShadowWord, takeAlpha(kShadowAlpha, away));
  }
}

// The three calls of the numeral or the GO: the light layer first, the grey 2 across and down and the shadow 8 across and 6 down; the shadow's ramp amplitude is 0x26, the others' 0x7F.
// `away(level)` is what the string's own ramp takes off a layer's word at that amplitude.
template <class Away>
void layoutLayers(DrawList& out, draw::PosedText call, float x, Away&& away) {
  for (std::int32_t layer = 0; layer < 3; ++layer) {
    call.x = x + kLayerOffset[layer][0];
    call.y = kY + kLayerOffset[layer][1];
    call.colour = numeralColour(layer, away(layer == 2 ? kShadowLevel : kFullAmplitude));
    out.push_back(call);
  }
}

void layoutDigit(DrawList& out, const FadeTable& fade, const assets::HudCountdown& countdown, std::int32_t clock) {
  const std::int32_t second = (clock - kDigitPhase) % kDigitPeriod;   // C's remainder: negative before the first digit's second, where every ramp is 0
  const char digit = static_cast<char>('3' - (clock - kDigitPhase) / kDigitPeriod);
  draw::PosedText call;
  call.scale = countdown.digitScale;
  call.turnX = (fadeRise(fade, second, kDigitTurnXLength, kDigitTurnXAmplitude) - static_cast<float>(kDigitTurnXAmplitude)) * countdown.digitDegree;
  call.turnY = fadeRise(fade, second, kDigitTurnYLength, kDigitTurnYAmplitude) * countdown.digitDegree - countdown.digitQuarter;
  call.slant = true;
  call.text = std::string(1, digit);
  layoutLayers(out, std::move(call), digit == '1' ? kOneX : kDigitX,
               [&](std::int32_t level) { return static_cast<std::int32_t>(static_cast<float>(level) - fadeRamp(fade, second, kDigitRise, kDigitHold, kDigitEnd, level)); });
}

void layoutGo(DrawList& out, const FadeTable& fade, const assets::HudCountdown& countdown, std::int32_t clock) {
  const std::int32_t since = clock - kDigitsEnd;
  draw::PosedText call;
  call.scale = (fadeRise(fade, since, kGoGrowLength, kGoGrowAmplitude) + fadeRise(fade, clock - kGoShrinkStart, kGoShrinkLength, kGoGrowAmplitude)) * countdown.goGrowth;
  call.turnX = fadeRise(fade, clock - kGoTurnStart, kGoTurnLength, kGoTurnAmplitude) * countdown.goDegree;
  call.centred = true;
  call.text = countdown.goText;
  layoutLayers(out, std::move(call), countdown.goX,
               [&](std::int32_t level) { return static_cast<std::int32_t>(static_cast<float>(level) - fadeRamp(fade, since, kGoRise, kGoHold, kGoEnd, level)); });
}

// What a ramp of `length` ticks at `position` takes off the three words: the curve to the shadow's amplitude and to the full one.
Fades rampFades(const FadeTable& fade, std::int32_t position, std::int32_t length) {
  return {static_cast<std::int32_t>(fadeRise(fade, position, length, kShadowLevel)), static_cast<std::int32_t>(fadeRise(fade, position, length, kFullAmplitude)),
          static_cast<std::int32_t>(fadeRise(fade, position, length, kFullAmplitude))};
}

void layoutRing(DrawList& out, const FadeTable& fade, std::int32_t clock) {
  const auto dash = [&](std::int32_t index, std::int32_t radius, const Fades& fades) { out.push_back(draw::Dash{index, radius, ringLayers(fades)}); };
  if (clock < kRingBuildEnd) {
    const std::int32_t second = (clock - kRingPhase) % kRingPeriod;   // C's remainder again: negative in the first ticks, where nothing is drawn
    const Fades fading = rampFades(fade, second - kRingFadeOrigin, kRingFadeLength);
    for (std::int32_t i = 0, wait = second; i < kDashes; ++i, wait -= kRingStagger) {
      if (second >= kRingFadeFromSecond) dash(i, kRingRadius, fading);
      else if (wait > 1) dash(i, kRingRadius, {});
      else if (wait > 0) dash(i, kRingRadius, {kRingBeginShadow, kRingBeginLayer, kRingBeginLayer});
    }
    return;
  }
  const Fades fading = rampFades(fade, clock - kRingOutStart, kRingOutLength);
  const std::int32_t radius = static_cast<std::int32_t>(static_cast<float>(kRingRadius) - fadeRise(fade, clock - kRingShrinkStart, kRingShrinkLength, kRingRadius));
  for (std::int32_t i = 0; i < kDashes; ++i) dash(i, radius, fading);
}

}  // namespace

void layoutCountdown(DrawList& out, const view::HudFacts& hud, const LayoutArt& art) {
  const std::int32_t clock = hud.startClock;
  if (clock <= 0) return;
  out.anchor(Anchor::Centre);
  if (clock < kDigitsEnd) layoutDigit(out, art.fade, art.countdown, clock);
  else layoutGo(out, art.fade, art.countdown, clock);
  layoutRing(out, art.fade, clock);
}

}  // namespace kamata::render::hud
