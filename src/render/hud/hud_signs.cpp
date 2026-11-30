#include "render/hud/hud_signs.h"

#include <cstdint>
#include <cstdio>
#include <string>

#include "assets/hud/hud_font.h"
#include "render/hud/hud_fade.h"
#include "render/hud/hud_time_signs.h"

namespace kamata::render::hud {
namespace {

constexpr ColourRef immediate(std::uint32_t word) { return {false, word}; }

// --- The message line (`0x255E80`, WRONG WAY) at its clock `t`: the string drawn by the mesh text (three times while it fades in: the line and a ghost to each side, closing in), then two
// lines that grow in from the two edges. The positions and amplitudes are the original's immediates (mode 6, the two-player race, has others and is K6). The text's alpha is the table
// word's 0x80 less what the fade takes off; the lines' alpha is the curve itself.
constexpr std::int32_t kMessageRise = 0x1E, kMessageSteady = 0x3C, kMessageHold = 0x5A, kMessageEnd = 0x78, kMessageX = 0x50, kMessageY = 0xF6;
constexpr std::int32_t kGhostAmplitude = 0x30, kMainAmplitude = 0x60, kLineRise = 0x20, kLineHold = 0x50, kLineEnd = 0x70, kLineWidth = 0x280;
constexpr std::int32_t kLineLeftY = 0xFC, kLineRightY = 0x100, kScaleFadeIn = 0, kScaleFadeOut = 1, kScaleSteady = 2;   // the scales' order in the executable
constexpr std::uint32_t kMessageTableIndex = 0xE3;

// --- The first-lap sign (`0x254870` kind 4: "QUALIFYING RANK" and the number): the text at (0x41, 0x178), a rule under it from 0x1A to 0x118 at row 0x187 and the number's sprite at
// (0xA4, 0x18E), column the rank. The sign's timer counts up; from 0x78 on it fades in over 0x1E ticks, holds to 0xD2 and fades out by 0xF0 of that (`signAlpha`). The second line the
// sign shows early (the timer under 0x78) is not laid out.
constexpr std::int32_t kSignStart = 0x78, kSignFadeTicks = 0x1E, kSignHoldEnd = 0xD2, kSignEnd = 0xF0;
constexpr std::int32_t kFirstLapRuleX = 0x1A, kFirstLapRuleEnd = 0x118, kFirstLapRuleY = 0x187, kRankSprite = 0x111, kRankX = 0xA4, kRankY = 0x18E;
constexpr std::uint32_t kSignTextColour = 0xEC, kSignRuleColour = 0xE8, kRankTableIndex = 0xEB;

// The pre-banner line's places and colours (`0x254870`'s tail).
constexpr std::int32_t kPreBannerArrow = 0xFD, kPreBannerArrowX = 0x18, kPreBannerArrowY = 0x192, kPreBannerArrowColumn = 3;
constexpr std::int32_t kPreBannerX = 0x36, kPreBannerY = 0x199, kPreBannerRuleX = 0x32, kPreBannerRuleY = 0x1A9, kPreBannerRuleEnd = 0x109, kPreBannerRuleEndOther = 0x176;
// The rule is the colour word 0xEA, which the table (built at run time) gives as bytes 94, 15, 4 in the owner's race: ours, fixed to those bytes (hud.md 9.11) until the table is decoded (D113).
constexpr std::uint32_t kPreBannerRuleBytes = 4u << 16 | 15u << 8 | 94u;
constexpr std::uint32_t kPreBannerArrowTint = 0x404040, kPreBannerTextBytes = 0x696B6E;   // the original's immediates: the arrow's bytes and the text's
// The ramps (`0x2585D8(timer, rise, hold, end, amplitude)`): the arrow's two, and the text's and rule's one over the timer less 0x28.
constexpr std::int32_t kArrowRampRise = 0x1E, kArrowRampHold = 0x5A, kArrowRampEnd = 0x78, kArrowBlipRise = 0x14, kArrowBlipHold = 0x14, kArrowBlipEnd = 0x28;
constexpr std::int32_t kTextRampStart = 0x28, kTextRampRise = 0x1E, kTextRampHold = 0x32, kTextRampEnd = 0x50;

// The place of the first-lap sign's text: the original's immediate. The lap, gain and section signs and the results reuse it (ours, hud.md 9.7).
constexpr std::int32_t kSignTextX = 0x41, kSignTextY = 0x178;

// --- The time sign's places and colours, the original's (`0x254870` case 2): its two lines are word 0xEA, its rule 0xEC. The section sign reuses its second line's place and its caption's x.
constexpr std::int32_t kTimeSignCaptionX = 0x56, kTimeSignCaptionY = 0x174, kTimeSignSecondX = 0x26, kTimeSignSecondY = 0x18B, kTimeSignRuleX = 0x3C, kTimeSignRuleEnd = 0xE0, kTimeSignRuleY = 0x182;
constexpr std::int32_t kTimeSignRise = 0x1E;
// --- The section sign's (`0x254870` case 3) row and rule, and the TIME UP banner's (`0x2564E0`) places, ramps and words.
constexpr std::int32_t kSectionRowX = 0x28, kSectionRowY = 0x18B, kSectionRuleX = 0x14, kSectionRuleY = 0x198, kSectionRuleEnd = 0x136;
constexpr std::uint32_t kSectionRowColour = 0xEB, kSectionRuleColour = 0xE4;
// (`kTimeUpRise` is the banner's own 0x1E, equal to the time sign's `kTimeSignRise` in the code but a separate immediate.)
constexpr std::int32_t kTimeUpGlowAcross = 6, kTimeUpGlowDown = 2, kTimeUpGlowAmplitude = 0x40;   // the glow's offset across and down and its fade amplitude (`0x2564E0`)
constexpr std::int32_t kTimeUpRise = 0x1E, kTimeUpMiddleAmplitude = 0x60, kTimeUpSideAmplitude = 0x30, kTimeUpX = 100, kTimeUpY = 0xF6, kTimeUpLineLeftY = 0xFE, kTimeUpLineRightY = 0x102;
constexpr std::int32_t kTimeUpScaleIn = 3, kTimeUpScaleRest = 4, kTimeUpScaleGlow = 5;   // the scales' order in the executable after the message line's three
constexpr std::uint32_t kTimeUpWord = 0xE2, kTimeUpGlowWord = 0xE6, kTimeUpLineWord = 0xE0;
constexpr std::uint32_t kTimeSignColour = 0xEA, kTimeSignRowColour = 0xE8;
constexpr std::int32_t kTimeSignTimeX = 0xE0, kTimeSignTimeY = 0x19E;   // the time sign's row; the section sign's stored time is at x 0x28 (`kSectionStoredX`)
constexpr std::int32_t kSectionStoredX = 0x28, kSectionDifferenceX = 0xDC, kSectionDifferenceY = 0x18D;

// --- The designed parts (ours, hud.md 9.7): the caption of the results, and the panel behind a sign. The original's panel is a textured 384 x 104 band at (0, 342), bytes (96, 96, 96) at alpha
// 0x40 in the stream at the first-lap sign's plateau, whose picture is a dark rounded shape that darkens the scene under the sign to about half. Ours is a flat black rectangle of the
// shape's body at alpha 0x40, faded with the sign (a light flat panel of the stream's colour measured worse than none).
constexpr std::int32_t kPanelAmplitude = 0x40;   // the panel's fade amplitude (`0x254870`: the ramp over 0x78 on, the rise of the time sign, and the results' constant)
constexpr std::uint32_t kPanelBytes = 0x606060;
constexpr std::int64_t kSecondsPerMinute = 60, kMillisecondsPerSecond = 1000;

// How much of the first-lap sign shows at `timer`, as the original's alpha 0 to 0x80: its fade runs over the timer less 0x78 (rise 0x1E, hold to 0xD2, end 0xF0, amplitude 0x7F: `0x254870`
// case 4), and the sign is not drawn outside it (the original draws it at alpha 1 there, which is invisible).
std::uint32_t signAlpha(const FadeTable& fade, std::int32_t timer) {
  const std::int32_t t = timer - kSignStart;
  return t < 0 || t >= kSignEnd ? 0u : fadedAlpha(fadeRamp(fade, t, kSignFadeTicks, kSignHoldEnd, kSignEnd, kFullAmplitude));
}

// `0x25B1B0(alpha << 24 | 0x606060)`: the panel behind the sign, `alpha` the truncated curve value (at most the panel's amplitude 0x40).
void signPanel(DrawList& out, std::uint32_t alpha) { out.push_back(draw::Panel{immediate(alpha << 24 | kPanelBytes)}); }

// The panel's alpha of a sign shown by the timer from 0x78 on (`0x254870`'s tail: the ramp of the first-lap sign at the panel's amplitude).
std::uint32_t signPanelAlpha(const FadeTable& fade, std::int32_t timer) {
  const std::int32_t t = timer - kSignStart;
  return t < 0 || t >= kSignEnd ? 0u : static_cast<std::uint32_t>(fadeRamp(fade, t, kSignFadeTicks, kSignHoldEnd, kSignEnd, kPanelAmplitude));
}

// A time in the narrow digits, as the original's formats `0x32B8F8` and `0x32B930` build it: `prefix`, the minutes, `'`, the seconds as two digits, `"` and the thousandths as three, the digits
// between toggles of the narrow mode (the control character 7) and the marks outside.
std::string narrowTime(const std::string& prefix, std::int64_t milliseconds) {
  if (milliseconds < 0) milliseconds = -milliseconds;
  const std::int64_t seconds = milliseconds / kMillisecondsPerSecond;
  char marks[16];
  std::snprintf(marks, sizeof marks, "%02lld", static_cast<long long>(seconds % kSecondsPerMinute));
  char thousandths[16];
  std::snprintf(thousandths, sizeof thousandths, "%03lld", static_cast<long long>(milliseconds % kMillisecondsPerSecond));
  const std::string toggle(1, draw::kNarrowToggle);
  return toggle + prefix + std::to_string(seconds / kSecondsPerMinute) + toggle + "'" + toggle + marks + toggle + "\"" + toggle + thousandths + toggle;
}

std::uint32_t messageAlpha(const FadeTable& fade, std::int32_t t, std::int32_t amplitude) { return fadedAlpha(fadeRamp(fade, t, kMessageRise, kMessageHold, kMessageEnd, amplitude)); }

void firstLapSign(DrawList& out, const view::HudFacts& hud, const LayoutArt& art) {
  const std::uint32_t alpha = signAlpha(art.fade, hud.banner.timer);
  if (alpha == 0) return;
  out.push_back(draw::Text{assets::kSignFont, kSignTextX, kSignTextY, art.signs.firstLap, table(kSignTextColour, alpha)});
  out.push_back(draw::Stroke{kFirstLapRuleX, kFirstLapRuleY, kFirstLapRuleEnd - kFirstLapRuleX, table(kSignRuleColour, alpha)});
  out.push_back(draw::Sprite{kRankSprite, kRankX, kRankY, art.rankLimit, 0, table(kRankTableIndex, alpha)});
  signPanel(out, signPanelAlpha(art.fade, hud.banner.timer));   // last: the first thing drawn is on top
}

// The time sign (kind 2, `0x254870` case 2): its two strings and a rule, rising only (the original's `0x2583F0(timer, 0x1E, 0x7F)`), then the time left as `%d"%03d` (`0x333D60`: the seconds of the minute and
// the thousandths of the banner's value, no minutes) in font 0x10 at (0xE0, 0x19E), word 0xE8.
void timeSign(DrawList& out, const view::HudFacts& hud, const LayoutArt& art) {
  const std::uint32_t alpha = fadedAlpha(fadeRise(art.fade, hud.banner.timer, kTimeSignRise, kFullAmplitude));
  out.push_back(draw::Text{assets::kSignFont, kTimeSignCaptionX, kTimeSignCaptionY, art.signs.warning, table(kTimeSignColour, alpha)});
  out.push_back(draw::Stroke{kTimeSignRuleX, kTimeSignRuleY, kTimeSignRuleEnd - kTimeSignRuleX, table(kSignTextColour, alpha)});
  out.push_back(draw::Text{assets::kNameFont, kTimeSignSecondX, kTimeSignSecondY, art.signs.countdown, table(kTimeSignColour, alpha)});
  const std::int32_t seconds = static_cast<std::int32_t>((hud.banner.value / kMillisecondsPerSecond) % kSecondsPerMinute), thousandths = static_cast<std::int32_t>(hud.banner.value % kMillisecondsPerSecond);
  char row[32];
  std::snprintf(row, sizeof row, "%d\"%03d", seconds, thousandths);
  out.push_back(draw::Text{assets::kSignFont, kTimeSignTimeX, kTimeSignTimeY, row, table(kTimeSignRowColour, alpha)});
  signPanel(out, static_cast<std::uint32_t>(fadeRise(art.fade, hud.banner.timer, kTimeSignRise, kPanelAmplitude)));
}

// A difference as the original prints it (`0x32B910`, `0x32B920`): `+` or `-`, the minutes, `'`, the seconds as two digits, `"` and the thousandths as three, plain digits.
std::string signedTime(std::int32_t difference) {
  const bool negative = difference < 0;
  const std::int32_t magnitude = negative ? static_cast<std::int32_t>(0u - static_cast<std::uint32_t>(difference)) : difference;
  const std::int32_t whole = static_cast<std::int32_t>(magnitude / kMillisecondsPerSecond);
  char text[48];
  std::snprintf(text, sizeof text, "%c%d'%02d\"%03d", negative ? '-' : '+', static_cast<std::int32_t>(whole / kSecondsPerMinute), static_cast<std::int32_t>(whole % kSecondsPerMinute), static_cast<std::int32_t>(magnitude % kMillisecondsPerSecond));
  return text;
}

// The section sign (kind 3, `0x254870` case 3), exact as code (D203 paid: the facts carry the section and the stored times): "SECTION TIME" in font 0xF at (0x56, 0x178) (word 0xEC), the row
// "S<n> :m'ss"mmm" in the narrow digits (`0x32B8F8`) at (0x28, 0x18B) in font 0x10 (word 0xEB), the difference from the stored section time (`0x32B910`, `0x32B920`; font 0xF at (0xDC, 0x18D), word 0xEA), a
// rule at row 0x198 from 0x14 to 0x136 (word 0xE4) and the stored time as "F  :m'ss"mmm" (`0x32B930`, font 0x10 at (0x28, 0x19E), word 0xE8), every word faded by the first-lap sign's ramp. The section is
// `(section + 2) % 3`, `section` the first player's car's word +0x208, the stored time `bestSections[that]`. Not in a recording or a frame (no race of the set crosses a section): proved as code only.
void sectionSign(DrawList& out, const view::HudFacts& hud, const LayoutArt& art) {
  const std::uint32_t alpha = signAlpha(art.fade, hud.banner.timer);
  if (alpha == 0) return;
  const std::int32_t section = (hud.section + 2) % 3;
  const std::int32_t index = section < 0 ? section + 3 : section;   // (the car's word is 0 to 2; a negative one is the C remainder's)
  const std::int32_t stored = hud.bestSections[static_cast<std::size_t>(index)];
  const std::int32_t value = hud.banner.value;
  out.push_back(draw::Text{assets::kNameFont, kTimeSignCaptionX, kSignTextY, art.signs.section, table(kSignTextColour, alpha)});
  out.push_back(draw::Text{assets::kSignFont, kSectionRowX, kSectionRowY, narrowTime("S" + std::to_string(section + 1) + " :", value < 0 ? -static_cast<std::int64_t>(value) : value), table(kSectionRowColour, alpha)});
  out.push_back(draw::Text{assets::kNameFont, kSectionDifferenceX, kSectionDifferenceY, signedTime(static_cast<std::int32_t>(static_cast<std::uint32_t>(value) - static_cast<std::uint32_t>(stored))), table(kTimeSignColour, alpha)});
  out.push_back(draw::Stroke{kSectionRuleX, kSectionRuleY, kSectionRuleEnd - kSectionRuleX, table(kSectionRuleColour, alpha)});
  out.push_back(draw::Text{assets::kSignFont, kSectionStoredX, kTimeSignTimeY, narrowTime("F  :", stored), table(kTimeSignRowColour, alpha)});
  signPanel(out, signPanelAlpha(art.fade, hud.banner.timer));
}

// The TIME UP banner (`0x2564E0(counter)`, which the facts call the results' overlay), exact as code and not in a frame (no recorded race reaches it): the string `" TIME    UP"` by the mesh text
// at (100, 246). Under 0x1E three copies at 100 less, 100 and 100 plus the distance `0x1E - counter` (word 0xE2, the middle one's fade amplitude 0x60 and the sides' 0x30), then one at rest and a
// glow (word 0xE6, fading in over the next 0x1E, rising 6 across and 2 down) and two lines at rows 0xFE and 0x102 growing from the edges (word 0xE0, alpha the ramp itself). The words' colours are
// designed (ours); the mesh text's colour is the base 0xA2 (or 0xA6 for the glow) plus the vertex index 0x40 (hud.md 9.10).
void timeUpBanner(DrawList& out, const view::HudFacts& hud, const LayoutArt& art) {
  const std::int32_t counter = hud.results;
  out.anchor(Anchor::Centre);
  if (counter < kTimeUpRise) {
    const std::int32_t apart = kTimeUpRise - counter;
    for (std::int32_t copy = -1; copy <= 1; ++copy) {
      const std::int32_t amplitude = copy == 0 ? kTimeUpMiddleAmplitude : kTimeUpSideAmplitude;
      out.push_back(draw::MeshText{kTimeUpScaleIn, kTimeUpX + copy * apart, kTimeUpY, art.timeUpText, table(kTimeUpWord, fadedAlpha(fadeRise(art.fade, counter, kTimeUpRise, amplitude)))});
    }
  } else {
    out.push_back(draw::MeshText{kTimeUpScaleRest, kTimeUpX, kTimeUpY, art.timeUpText, table(kTimeUpWord)});
    const std::int32_t since = counter - kTimeUpRise;
    const std::int32_t across = static_cast<std::int32_t>(fadeRise(art.fade, since, kTimeUpRise, kTimeUpGlowAcross)), down = static_cast<std::int32_t>(fadeRise(art.fade, since, kTimeUpRise, kTimeUpGlowDown));
    out.push_back(draw::MeshText{kTimeUpScaleGlow, kTimeUpX + across, kTimeUpY + down, art.timeUpText, table(kTimeUpGlowWord, fadedAlpha(fadeRise(art.fade, since, kTimeUpRise, kTimeUpGlowAmplitude)))});
  }
  const std::uint32_t lineAlpha = static_cast<std::uint32_t>(fadeRise(art.fade, counter, kTimeUpRise, kFullAmplitude));
  const std::int32_t length = static_cast<std::int32_t>(fadeRise(art.fade, counter, kTimeUpRise, kLineWidth));
  out.anchor(Anchor::Stretch);
  out.push_back(draw::Stroke{0, kTimeUpLineLeftY, length, table(kTimeUpLineWord, lineAlpha)});
  out.push_back(draw::Stroke{kLineWidth - length, kTimeUpLineRightY, length, table(kTimeUpLineWord, lineAlpha)});
}

}  // namespace

void layoutMessage(DrawList& out, const view::HudFacts& hud, const LayoutArt& art) {
  const std::int32_t t = hud.messageShown;
  if (t < 0) return;
  out.anchor(Anchor::Centre);   // the text spans x 50 to 590: its cluster is centred (Fukami's rule); the two lines span the screen and stretch with it (hud.md 9.12)
  if (t < kMessageRise) {
    // Three copies while it fades in (the original's loop runs for -1, 0 and 1): the main line at rest in the middle and a fainter copy this far to each side, the left one drawn first.
    const std::int32_t apart = kMessageRise - t;
    for (std::int32_t copy = -1; copy <= 1; ++copy) {
      const std::int32_t amplitude = copy == 0 ? kMainAmplitude : kGhostAmplitude;
      out.push_back(draw::MeshText{kScaleFadeIn, kMessageX + copy * apart, kMessageY, art.messageText, table(kMessageTableIndex, messageAlpha(art.fade, t, amplitude))});
    }
  } else if (t < kMessageSteady) {
    out.push_back(draw::MeshText{kScaleSteady, kMessageX, kMessageY, art.messageText, table(kMessageTableIndex)});
  } else {
    out.push_back(draw::MeshText{kScaleFadeOut, kMessageX, kMessageY, art.messageText, table(kMessageTableIndex, messageAlpha(art.fade, t, kFullAmplitude))});
  }
  const std::uint32_t lineAlpha = static_cast<std::uint32_t>(fadeRamp(art.fade, t, kLineRise, kLineHold, kLineEnd, kFullAmplitude));
  const std::int32_t length = static_cast<std::int32_t>(fadeRamp(art.fade, t, kMessageRise, kMessageHold, kMessageEnd, kLineWidth));
  if (length <= 0) return;
  out.anchor(Anchor::Stretch);
  out.push_back(draw::Stroke{0, kLineLeftY, length, table(kMessageTableIndex, lineAlpha)});
  out.push_back(draw::Stroke{kLineWidth - length, kLineRightY, length, table(kMessageTableIndex, lineAlpha)});
}

// The line a sign shows before its timer reaches 0x78 (`0x254870`'s tail for every kind but the time sign): the blinking arrow `0xFD` at (0x18, 0x192), a line of text at (0x36, 0x199) ("RACE
// INFORMATION" for the first-lap sign) and a rule under it (0x32 to 0x109, or to 0x176 for the other signs' longer text). The arrow's alpha is the sum of two ramps (the bytes are 0x40), the
// text's and the rule's one ramp (the text's bytes 0x6E, 0x6B, 0x69; the rule is the table word 0xEA, bytes 94, 15, 4 in the owner's race). [verified] against the GS stream of fields 4,695 to 4,701.
void preBannerLine(DrawList& out, const view::HudFacts& hud, const LayoutArt& art) {
  const std::int32_t t = hud.banner.timer;
  const bool shown = hud.banner.kind == view::kBannerFirstLap || hud.banner.kind == view::kBannerLap || hud.banner.kind == view::kBannerGain || hud.banner.kind == view::kBannerSection;
  if (!shown || t < 0 || t >= kSignStart) return;
  const bool firstLap = hud.banner.kind == view::kBannerFirstLap;
  const std::uint32_t arrowAlpha = static_cast<std::uint32_t>(fadeRamp(art.fade, t, kArrowRampRise, kArrowRampHold, kArrowRampEnd, kFullAmplitude) + fadeRamp(art.fade, t, kArrowBlipRise, kArrowBlipHold, kArrowBlipEnd, kFullAmplitude));
  out.push_back(draw::Sprite{kPreBannerArrow, kPreBannerArrowX, kPreBannerArrowY, kPreBannerArrowColumn, 0, immediate(arrowAlpha << 24 | kPreBannerArrowTint)});
  const float ramp = fadeRamp(art.fade, t - kTextRampStart, kTextRampRise, kTextRampHold, kTextRampEnd, kFullAmplitude);
  const std::uint32_t textAlpha = static_cast<std::uint32_t>(ramp);
  out.push_back(draw::Text{assets::kSignFont, kPreBannerX, kPreBannerY, firstLap ? art.signs.raceInfo : art.signs.raceInfoOther, immediate(textAlpha << 24 | kPreBannerTextBytes)});
  const std::uint32_t ruleAlpha = fadedAlpha(ramp);
  out.push_back(draw::Stroke{kPreBannerRuleX, kPreBannerRuleY, (firstLap ? kPreBannerRuleEnd : kPreBannerRuleEndOther) - kPreBannerRuleX, immediate(ruleAlpha << 24 | kPreBannerRuleBytes)});
}

void layoutSigns(DrawList& out, const view::HudFacts& hud, const LayoutArt& art) {
  out.anchor(Anchor::Left);   // a sign with its text, rule, number and panel is one cluster at x 0 to 384 of the screen, centre -128: the left edge's (Fukami's rule, hud.md 9.12)
  switch (hud.banner.kind) {
    case view::kBannerFirstLap: firstLapSign(out, hud, art); break;
    case view::kBannerTime: timeSign(out, hud, art); break;
    case view::kBannerLap:
    case view::kBannerGain:
      if (layoutTimeSign(out, hud, art)) signPanel(out, signPanelAlpha(art.fade, hud.banner.timer));   // last: the first thing drawn is on top
      break;
    case view::kBannerSection: sectionSign(out, hud, art); break;
    default: break;
  }
  preBannerLine(out, hud, art);
  if (hud.results >= 0) {
    timeUpBanner(out, hud, art);
  }
}

}  // namespace kamata::render::hud
