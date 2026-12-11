#include "render/hud/hud_time_signs.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

#include "assets/hud/hud_font.h"
#include "render/hud/hud_fade.h"

namespace kamata::render::hud {
namespace {

// The sign's pieces (`0x254870` cases 0 and 1): sprites of the common sheet, by the executable's table index.
constexpr std::int32_t kGlyphSprite = 0x111, kArrowSprite = 0xFD, kIconSprite = 0x104, kDashSprite = 0x103, kBadgeSprite = 0x102;
constexpr std::int32_t kGlyphX = 0x50, kGlyphY = 0x16E, kNameCentre = 0xB4, kNameY = 0x19C;
constexpr std::int32_t kBadgeWidthInset = 0x25, kBadgeLeavingWidth = 0xB4;   // the lap sign's arrow: its width is the place less the inset, the leaving width once the sign leaves (`0x254F84`)
constexpr std::int32_t kSignStart = 0x78;   // the timer at which the sign begins (the original's panel fade starts here too)
// The colour table words the pieces use (the table is the executable's, built at run time: ours are designed colours, observed in the stream of the owner's frame 11,106).
constexpr std::uint32_t kName = 0xEB, kTime = 0xEC, kArrow = 0xED, kIconBack = 0xE9, kBadge = 0xEA, kFirstChaser = 0xDC;

// The width of each glyph's advance by its column: the digits, the minutes' and seconds' marks, the signs (`0x254870`'s table).
constexpr std::array<std::int32_t, 15> kAdvance = {0x12, 0xD, 0x13, 0x12, 0x14, 0x12, 0x13, 0x12, 0x12, 0x12, 0xB, 0x10, 0x12, 0xB, 0};
constexpr std::int32_t kBlank = 0xE, kMinuteMark = 10, kSecondMark = 0xB, kSignColumn = 0xC;   // the glyph columns the time uses besides the digits

// `0x257F00(word, trunc(127 - curve))`: the alpha of a table word after the fade took `127 - curve` off it.
std::uint32_t reduced(std::uint32_t alpha, float curve) { return takeAlpha(alpha, static_cast<std::int32_t>(127.0f - curve)); }

struct Sign {
  DrawList& out;
  const LayoutArt& art;
  std::int32_t t;   // the sign's timer
  std::int32_t kind;

  float ramp(std::int32_t at, std::int32_t rise, std::int32_t hold, std::int32_t end) const { return fadeRamp(art.fade, at, rise, hold, end, kFullAmplitude); }

  // A piece the fade has left at alpha 1 is not drawn (ours): the original draws it, and on the chip it is invisible; Fukami's blend rounding leaves speckles of it (the dashes under the
  // name at frame 11,106). Ends when Kamata's own blend is checked not to speckle at alpha 1.
  static bool invisible(const ColourRef& colour) { return (colour.fromTable ? colour.alpha : colour.value >> 24) < 2; }

  void sprite(std::int32_t index, std::int32_t x, std::int32_t y, std::int32_t column, const ColourRef& colour, std::int32_t width = -1) {
    if (!invisible(colour) && width != 0) out.push_back(draw::Sprite{index, x, y, column, 0, colour, width});
  }

  // The time in ten glyph sprites: the sign's mark (the plus of the gain sign: two glyphs on one place), the minutes (the tens blank under ten), the seconds, the thousandths.
  void time(std::int64_t milliseconds, const ColourRef& colour) {
    const std::int64_t whole = milliseconds / 1000, ms = milliseconds % 1000;
    const std::int64_t minutes = whole / 60, seconds = whole % 60;
    std::array<std::int32_t, 10> glyph;
    if (minutes < 10) {
      glyph[0] = kBlank;
      glyph[1] = kind + kSignColumn;
    } else {
      glyph[0] = kind + kSignColumn;
      glyph[1] = static_cast<std::int32_t>(minutes / 10);
    }
    glyph[2] = static_cast<std::int32_t>(minutes % 10);
    glyph[3] = kMinuteMark;
    glyph[4] = static_cast<std::int32_t>(seconds / 10);
    glyph[5] = static_cast<std::int32_t>(seconds % 10);
    glyph[6] = kSecondMark;
    glyph[7] = static_cast<std::int32_t>(ms / 100);
    glyph[8] = static_cast<std::int32_t>((ms / 10) % 10);
    glyph[9] = static_cast<std::int32_t>(ms % 10);
    std::int32_t x = minutes < 10 ? 0 : -0x10;
    for (const std::int32_t column : glyph) {
      sprite(kGlyphSprite, x + kGlyphX, kGlyphY, column, colour);
      x += kAdvance[static_cast<std::size_t>(column)];
    }
  }

  void name(const ColourRef& colour) {
    if (!invisible(colour)) out.push_back(draw::Text{assets::kNameFont, kNameCentre - art.rivalWidth / 2, kNameY, art.signs.rival, colour});
  }

  // The blinking arrow's frame: the timer in fours, six frames to and fro (0 to 3 and back).
  std::int32_t blink() const {
    std::int32_t phase = ((t < 0 ? t + 3 : t) >> 2) % 6;
    if (phase > 3) phase = 6 - phase;
    return std::abs(phase);
  }

  // Kind 1, the gain sign (`0x254870` case 1).
  void gain(std::int64_t milliseconds) {
    const std::int32_t slide = t < kSignStart ? 0 : (t - kSignStart) * 5 / 3;
    name(table(kName, reduced(kFullAlpha, ramp(t - kSignStart, 0x1E, 0xD2, 0xF0))));
    time(milliseconds, table(kTime, reduced(kFullAlpha, ramp(t - 0xB4, 0x1E, 0x96, 0xB4))));
    sprite(kArrowSprite, 0x11C - slide, 0x180, blink(), table(kArrow, reduced(kFullAlpha, ramp(t - 0x96, 0x14, 0xB4, 0xD2))));
    // The icons that slide in after 0x9C, at most four, each fading on its own ramp (the third piece's colour is the next of the table's chasers).
    const std::int32_t since = t - 0x9C;
    std::int32_t offset = since < 0 ? 0 : (since * 7) >> 2;
    if (since > 0) {
      std::int32_t shifted = t, remaining = since, travelled = 0, count = 0, chaser = static_cast<std::int32_t>(kFirstChaser);
      do {
        offset -= 0x1E;
        const std::uint32_t alpha = reduced(kFullAlpha, fadeRamp(art.fade, remaining, 0x14, 0x202 - shifted, 0x220 - shifted, kFullAmplitude));
        const std::int32_t x = 0x108 - offset;
        sprite(kIconSprite, x, 0x184, 3, table(kIconBack, alpha));
        sprite(kIconSprite, x, 0x184, 2, table(kName, alpha));
        sprite(kIconSprite, x, 0x184, blink() % 2, table(static_cast<std::uint32_t>(chaser), alpha));
        shifted += 0x12;
        remaining -= 0x12;
        travelled += 0x12;
        ++count;
        ++chaser;
      } while (travelled < since && count < 4);
    }
    // The dashes are the arrow's word in the code, but the stream's vertex bytes are (94, 15, 4): an immediate of those bytes (ours, observed).
    const ColourRef dashes{false, reduced(kFullAlpha, ramp(t - 0x8C, 0x14, 0xBE, 0xDC)) << 24 | 4u << 16 | 15u << 8 | 94u};
    if (0x118 - slide > 0) {
      std::int32_t x = 0;
      do {
        x += 0x14;
        sprite(kDashSprite, x, 0xE, 0, dashes);
      } while (x < 0x118 - slide && x < 200);
    }
  }

  // Kind 0, the lap sign (`0x254870` case 0): the same time and name, the arrow and the badge slide off at the end.
  void lap(std::int64_t milliseconds) {
    const float rise = ramp(t - kSignStart, 0x1E, 0xD2, 0xF0);
    const std::uint32_t nameAlpha = reduced(reduced(kFullAlpha, rise), rise);   // the original takes the fade off the word twice
    name(table(kName, nameAlpha));
    time(milliseconds, table(kTime, reduced(kFullAlpha, ramp(t - 0x96, 0x1E, 0xB4, 0xD2))));
    const bool leaving = t >= 0xED;
    const std::int32_t slide = leaving ? (t - 0xED) * 3 : 0;
    sprite(kArrowSprite, 0xFA - slide, 0x180, blink(), table(kArrow, reduced(kFullAlpha, ramp(t - 0x96, 0x14, 0xB4, 0xD2))));
    std::int32_t place = 0xD9;
    if (static_cast<std::uint32_t>(t - 0xCF) > 0x1D) place = leaving ? t - 0x14 : (t >= kSignStart ? (t - kSignStart) * 5 / 2 : 0);
    const std::uint32_t iconAlpha = reduced(kFullAlpha, ramp(t - 0x96, 0x1E, 0xB4, 0xD2));
    sprite(kIconSprite, 0xFE - place, 0x182, 4, table(kName, iconAlpha));
    sprite(kIconSprite, 0xFE - place, 0x182, blink() % 2, table(kIconBack, iconAlpha));
    // The arrow from the ghost to Pac-Man: before drawing it the original writes its width into the sprite table (`0x254F84` to `0x254FC0`, the record's +0x10): the place less 0x25 while
    // the ghost slides out (at least 0, so the arrow's tail stays at x 0xD4 + 0x42 - 0x25 = 241, short of Pac-Man at 0xFA), 0xB4 once the sign leaves. The width cuts the picture as well
    // (the sprite's texels run with it): the head stays, the tail is cut off.
    const std::int32_t badgeWidth = leaving ? kBadgeLeavingWidth : std::max(0, place - kBadgeWidthInset);
    if (leaving) place = 0xD9;
    sprite(kBadgeSprite, 0xD4 - place, 0xC, 0, table(kBadge, reduced(kFullAlpha, ramp(t - kSignStart, 0x1E, 0x75, 0x84))), badgeWidth);
  }
};

}  // namespace

bool layoutTimeSign(DrawList& out, const view::HudFacts& hud, const LayoutArt& art) {
  if (hud.banner.timer < kSignStart || (hud.banner.kind != view::kBannerGain && hud.banner.kind != view::kBannerLap)) return false;
  Sign sign{out, art, hud.banner.timer, hud.banner.kind};
  const std::int64_t milliseconds = hud.banner.value < 0 ? -static_cast<std::int64_t>(hud.banner.value) : hud.banner.value;
  if (hud.banner.kind == view::kBannerGain) sign.gain(milliseconds);
  else sign.lap(milliseconds);
  return true;
}

}  // namespace kamata::render::hud
