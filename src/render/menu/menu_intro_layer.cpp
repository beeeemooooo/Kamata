#include "render/menu/menu_intro_layer.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/trig.h"
#include "render/menu/chip_space.h"

namespace kamata::render::menu {
namespace {

// ---- The game's numbers (docs/status/k8/r5.md 1), tagged by where they are read. -------------------------------------------------------------------------------------------------------------------------------
constexpr float kFull = 128.0f;                            // the chip's 0x80 is full strength for an alpha and for a modulating colour
constexpr float kScreenWidth = 640.0f, kScreenHeight = 448.0f;
constexpr float kCentreX = 320.0f, kCentreY = 224.0f;      // `0x23FC28` adds 0x8000 (2048 pixels) to a position: the chip's coordinate 2048 is x 320 and, in lines of a field, y 112 (two layer lines each)
constexpr float kBandTop = 96.0f, kBandHeight = 256.0f;    // the pictures' window between the two black bars [@ 0x24A958: Y 1936..1984 and 2112..2160]
// 0x24AC20: the dimming quad over what the pictures drew (alpha 0x34, no texture, black) [@ 0x24AC20 -> 0x2432F0(list, 0x34, 0)].
constexpr int kDimAlpha = 0x34;
// 0x24AAD0: the scan lines, 64 lines of the band, a field line apart, in the colour 0x8055A93D [@ 0x24AAD0]; each blends toward it by `fix / 128`: the frame over 15 for the first 0x78 frames, 8, and the
// frames left over 15 from 0x1680.
constexpr int kScanLines = 64;
constexpr float kScanPitch = 4.0f, kScanThickness = 2.0f;
constexpr float kScanRed = 0x3D, kScanGreen = 0xA9, kScanBlue = 0x55;
constexpr std::uint32_t kScanRise = 0x78, kScanFall = 0x1680, kEnd = 0x16F8;
constexpr int kScanHold = 8, kScanStep = 15;
// 0x24A9D0: the title plate, a sprite of 296 by 56 at (336, 32) of the picture 7's first cell, its alpha rising over 0x5A frames from frame 0x1E0, full until 0x14A1 frames after that, falling over 0x78 [@ 0x24A9D0].
constexpr float kPlateX = 336.0f, kPlateY = 32.0f;
constexpr std::int32_t kPlateStart = 0x1E0, kPlateRise = 0x5A, kPlateFall = 0x14A1, kPlateEnd = 0x1518, kPlateOut = 0x78;
// 0x24A388: the cursor: a dark box of 8 by 10 and a light one a pixel up and left of it [@ 0x24A388].
constexpr float kCursorWidth = 8.0f, kCursorHeight = 10.0f;
constexpr float kCursorDark = 0x30 / 255.0f, kCursorLight = 0xE0 / 255.0f;

Quad2d solid(float x, float y, float width, float height, Rgba colour, Blend2d blend) {
  Quad2d q;
  q.x = x, q.y = y, q.width = width, q.height = height;
  q.colour = colour;
  q.blend = blend;
  return q;
}

// The pictures: `0x23FC28` draws the whole picture over the position of its centre, twice (the texture offset by a half and by a whole texel), each adding `fix / 128` of the picture, `fix` being half the slot's
// alpha `(int)(ratio * 128)`. So the sum is the picture at `2 * fix / 128`, and the texel offset shows the picture's own texel at each pixel [@ 0x23FC28; the offset is assumed to be the cell's own: its tables'
// padding column and row lie on the far side].
void pictureQuads(const IntroSlotDraw& slot, const MenuIntroArt& art, std::vector<Quad2d>& out) {
  if (slot.picture >= art.pictures.size() || art.pictures[slot.picture].texture == kNoTexture || slot.width == 0 || slot.height == 0) return;
  const MenuIntroArt::Picture& picture = art.pictures[slot.picture];
  if (!std::isfinite(slot.ratio) || slot.ratio <= 0.0f) return;   // a ratio is 0 to 1; a word that is not is not drawn
  const int alpha = static_cast<int>(static_cast<double>(std::min(slot.ratio, 2.0f)) * 128.0);
  const int fix = alpha / 2;
  if (fix <= 0) return;
  const float width = static_cast<float>(slot.width), height = static_cast<float>(slot.height);
  const float left = kCentreX + std::trunc(slot.x) / 16.0f - width / 2.0f;
  const float top = kCentreY + std::trunc(slot.y) / 8.0f - height / 2.0f;
  // Only the 640 by 448 screen is the picture's: what lies beyond its sides is cut (a wider layer must not show it).
  const float x0 = std::max(left, 0.0f), x1 = std::min(left + width, kScreenWidth);
  const float y0 = std::max(top, kBandTop), y1 = std::min(top + height, kBandTop + kBandHeight);
  if (x1 <= x0 || y1 <= y0) return;
  Quad2d q;
  q.x = x0, q.y = y0, q.width = x1 - x0, q.height = y1 - y0;
  const float across = static_cast<float>(picture.width), down = static_cast<float>(picture.height);
  q.u0 = (x0 - left) / across;   // texels of the picture from its left edge, over its width
  q.u1 = (x1 - left) / across;
  q.v0 = (y0 - top) / down;
  q.v1 = (y1 - top) / down;
  q.texture = picture.texture;
  q.colour = Rgba{1.0f, 1.0f, 1.0f, static_cast<float>(2 * fix) / kFull};
  q.blend = Blend2d::Additive;
  q.filter = Filter2d::Point;
  out.push_back(q);
}

// ---- The bodies (0x24AFB8, 0x24B5B0, 0x24BB88, 0x24BFA0): sprites cut from the sheets, drawn inside the band (the scissor of 0x24A198: lines 48 to 175 of a field) ---------------------------------------------------

constexpr float kSpriteNudge = 1.0f;   // [ours, measured]: see `spriteQuad`

float layerX(std::uint32_t word) { return chip::layerX(static_cast<float>(word & 0xFFFFu)); }
float layerY(std::uint32_t word) { return chip::layerY(static_cast<float>(word >> 16 & 0xFFFFu)); }

// A sprite over the layer box (x0, y0) to (x1, y1), from its window of its picture, clipped to the band and the screen as the scissor does; `alpha` is the game's (0x80 full). The texture is sampled in its window with
// the filter linear and the corner at the window's own coordinate (the chip's coordinate of a texel's centre is half a texel in), as the chip's sprite does.
void spriteQuad(const MenuIntroArt& art, const IntroSpriteArt& sprite, float x0, float y0, float x1, float y1, int alpha, std::vector<Quad2d>& out) {
  if (sprite.picture >= art.pictures.size() || alpha <= 0 || !(x1 > x0) || !(y1 > y0)) return;
  // The stock frames show the table's sprites one layer pixel right of and below their corners (measured: the whole-pixel shift of the host's picture that best matches the oracle's, over the bodies of walk W11
  // at 597 by 448: one pixel right and down for the four bodies, none for the plate and the slots' pictures): the corners are the chip's with a half pixel in, which the game's sprites draw from the next pixel [measured].
  x0 += kSpriteNudge, x1 += kSpriteNudge, y0 += kSpriteNudge, y1 += kSpriteNudge;
  const MenuIntroArt::Picture& picture = art.pictures[sprite.picture];
  if (picture.texture == kNoTexture || picture.width == 0 || picture.height == 0) return;
  const float cx0 = std::max(x0, 0.0f), cx1 = std::min(x1, kScreenWidth), cy0 = std::max(y0, kBandTop), cy1 = std::min(y1, kBandTop + kBandHeight);
  if (!(cx1 > cx0) || !(cy1 > cy0)) return;
  const float du = sprite.u1 - sprite.u0, dv = sprite.v1 - sprite.v0;
  const float across = static_cast<float>(picture.width), down = static_cast<float>(picture.height);
  Quad2d q;
  q.x = cx0, q.y = cy0, q.width = cx1 - cx0, q.height = cy1 - cy0;
  q.u0 = (sprite.u0 + du * (cx0 - x0) / (x1 - x0)) / across;
  q.u1 = (sprite.u0 + du * (cx1 - x0) / (x1 - x0)) / across;
  q.v0 = (sprite.v0 + dv * (cy0 - y0) / (y1 - y0)) / down;
  q.v1 = (sprite.v0 + dv * (cy1 - y0) / (y1 - y0)) / down;
  q.texture = picture.texture;
  q.colour = Rgba{1.0f, 1.0f, 1.0f, std::min(1.0f, static_cast<float>(alpha) / kFull)};
  q.blend = Blend2d::Alpha;
  q.filter = Filter2d::Linear;
  out.push_back(q);
}

// A sprite at the chip's corner words (`0x24B1E0`).
void wordsQuad(const MenuIntroArt& art, const IntroSpriteArt& sprite, std::uint32_t start, std::uint32_t end, int alpha, std::vector<Quad2d>& out) {
  spriteQuad(art, sprite, layerX(start), layerY(start), layerX(end), layerY(end), alpha, out);
}

// A sprite of a record of 0x20 bytes at (x, y) in the chip's sixteenths (`0x24B248`): its size is the record's, a pixel across per sixteenth of 16 and two lines down per sixteenth of 16 of a field line.
void placedQuad(const MenuIntroArt& art, const IntroPlacedArt& record, std::int32_t x, std::int32_t y, int alpha, std::vector<Quad2d>& out) {
  const float left = static_cast<float>(x) / 16.0f, top = static_cast<float>(y) / 8.0f;
  spriteQuad(art, record.sprite, left, top, left + static_cast<float>(record.width) / 16.0f, top + static_cast<float>(record.height) / 8.0f, alpha, out);
}

// The first body, frames 0x342 to 0x59F of the show: eighteen pieces come in one after another (`0x24AD70`: a glow that shrinks while it brightens, then the piece itself), hold, and fade together.
void firstBody(std::uint32_t frame, const MenuIntroArt& art, std::vector<Quad2d>& out) {
  constexpr std::int32_t kStart = 0x342, kLength = 0x25E, kBegin = 0xB0, kLife = 0x128, kStagger = 6, kSettle = 0x98, kFadeStart = 0x160, kFadeLength = 0x78;
  constexpr std::int32_t kGrowEnd = 0x32, kGrowIn = 0x1E, kGrowOut = 0x14;
  const std::int32_t t = static_cast<std::int32_t>(frame) - kStart;
  if (t < 0 || t >= kLength) return;
  const std::int32_t u = t - kBegin;
  if (u < 0 || u >= kLife) return;
  const IntroBodiesArt& b = art.bodies;
  if (u < kSettle) {
    std::int32_t local = u;
    for (const IntroGrowArt& r : b.grow) {
      if (local < 0) break;
      if (local < kGrowEnd) {
        std::int32_t hw = r.halfWidth, hh = r.halfHeight, alpha;
        if (local < kGrowIn) {
          const float scale = static_cast<float>(kGrowIn - local) * b.growStep + 1.0f;
          hw = static_cast<std::int32_t>(scale * static_cast<float>(r.halfWidth));
          hh = static_cast<std::int32_t>(scale * static_cast<float>(r.halfHeight));
          alpha = (local << 7) / kGrowIn;
        } else {
          alpha = (kGrowEnd - local) * 0x80 / kGrowOut;
        }
        const auto half = [](std::int32_t v) { return static_cast<std::uint32_t>(v) & 0xFFFFu; };   // each half of a coordinate word is 16 bits
        const std::uint32_t lo = half(r.centreX - hw) | half(r.centreY - hh) << 16;
        const std::uint32_t hi = half(r.centreX + hw) | half(r.centreY + hh) << 16;
        wordsQuad(art, r.grow, lo, hi, alpha, out);
      }
      if (local > kGrowIn) wordsQuad(art, r.settled, r.settledStart, r.settledEnd, local < kGrowEnd ? (local - kGrowIn) * 0x80 / kGrowOut : 0x80, out);
      local -= kStagger;
    }
  } else {
    const std::int32_t past = t - kFadeStart;
    const int alpha = past < 1 ? 0x80 : 0x80 - past * 0x80 / kFadeLength;
    for (const IntroGrowArt& r : b.grow) wordsQuad(art, r.settled, r.settledStart, r.settledEnd, alpha, out);
  }
}

// What the interpolation `0x242ED0` makes of two vectors of words: each word goes to float, `from + (to - from) * s`, and back, cut toward zero.
std::int32_t lerpWord(std::int32_t from, std::int32_t to, float s) {
  const float f = static_cast<float>(from);
  return static_cast<std::int32_t>(f + (static_cast<float>(to) - f) * s);
}

// The second body, frames 3000 to 3719: three groups of marks fade in and out (`0x24B1E0`), then the four icons slide across by a smoothed step and each shows its two sprites (`0x24B248`).
void secondBody(std::uint32_t frame, const MenuIntroArt& art, std::vector<Quad2d>& out) {
  constexpr std::int32_t kStart = 3000, kLength = 0x2D0, kFirst = 0x83;
  constexpr std::array<std::int32_t, 3> kBegin = {0x82, 0x1C8, 0x1F0}, kIn = {0x3C, 0x28, 0x1E}, kOut = {0x28, 0x3C, 0x3C}, kEnd = {0x16E, 0x108, 0xE0}, kCount = {2, 2, 4};
  constexpr std::int32_t kMoveStart = 0x1A4, kMoveLength = 100, kHold = 0x208, kLabelRow = 0x3B0, kLabelFade = 0x3C, kFirstLabel = 0x79, kClose = 0x294;
  constexpr std::array<std::int32_t, 4> kAppear = {0x1A4, 0x1DA, 0x1D1, 0x1C8};
  const std::int32_t t = static_cast<std::int32_t>(frame) - kStart;
  if (t < 0 || t >= kLength) return;
  const IntroBodiesArt& b = art.bodies;
  if (t >= kFirst) {   // 0x24B5B0's first loop
    std::size_t record = 0;
    std::int32_t since = t - kBegin[0];
    for (std::size_t k = 0; k < kBegin.size() && since > 0; ++k) {
      if (since < kEnd[k]) {
        const std::int32_t fadeOut = kEnd[k] - kOut[k];
        int alpha = 0x80;
        if (since < kIn[k]) alpha = since * 128 / kIn[k];
        else if (fadeOut < since) alpha = 0x80 - (since - fadeOut) * 0x80 / kOut[k];
        for (std::int32_t i = 0; i < kCount[k]; ++i, ++record) wordsQuad(art, b.pairs[record].sprite, b.pairs[record].start, b.pairs[record].end, alpha, out);
      } else {
        record += static_cast<std::size_t>(kCount[k]);
      }
      if (k + 1 < kBegin.size()) since = t - kBegin[k + 1];
    }
  }
  std::array<std::int32_t, 4> at = b.travelFrom;
  const std::int32_t moved = t - kMoveStart;
  if (moved >= kMoveLength) {
    at = b.travelTo;
  } else if (moved >= 1) {
    const float s = (core::gameSin(static_cast<float>(moved) * b.smoothStep + b.smoothBase) + 1.0f) * 0.5f;
    for (std::size_t i = 0; i < at.size(); ++i) at[i] = lerpWord(b.travelFrom[i], b.travelTo[i], s);
  }
  const bool early = t < kHold;
  if (early) {
    int alpha = moved < 0 ? 0x80 : 0x80 - moved * 0x80 / kMoveLength;
    const std::int32_t shown = t - 0x3C;
    if (shown > 0) {
      if (moved < 0) alpha = shown < kLabelFade ? shown * 0x80 / kLabelFade : 0x80;
      placedQuad(art, b.labels[0], at[0], kLabelRow, alpha, out);
    }
    if (t < kFirstLabel) placedQuad(art, b.labels[1], at[0], kLabelRow, t < kLabelFade ? (t << 7) / kLabelFade : 0x80, out);
  }
  if (t > kMoveStart) {
    const std::int32_t closing = t - kClose;
    int alpha = closing < 0 ? 0x80 : 0x80 - closing * 0x80 / kLabelFade;
    for (std::size_t k = 0; k < kAppear.size(); ++k) {
      const std::int32_t shown = t - kAppear[k];
      if (shown < 0) continue;
      if (closing < 0) alpha = early ? shown * 0x80 / (kHold - kAppear[k]) : 0x80;
      placedQuad(art, b.labels[0], at[k], kLabelRow, alpha, out);
      placedQuad(art, b.labels[2], at[k], kLabelRow, alpha, out);
    }
  }
}

// The third body's second part, 0x78 frames from frame 0x3C0 of it: the band goes dark by the alpha `a` of the game's own ramp (0x80 down to 0) except where the mark `corner` (its pivot at x 320, rising, scaled from 0.5 to
// 2) lets it through: the game writes `a` into the chip's alpha plane over the band, then the mark's alpha (the texels' times `a`) over its rectangle, then darkens the band by `1 - alpha` [@ 0x24BB88: ALPHA_2 0x6A then
// 0x56]. Here: a black quad of alpha `a` on each part of the band outside the mark's rectangle, and the mark as a black quad of its own shape.
void closingMask(std::int32_t local, const MenuIntroArt& art, std::vector<Quad2d>& out) {
  constexpr std::int32_t kRamp = 0x78, kPivotX16 = 0x1400, kRise16 = -0x58, kBase16 = 0x7C8;
  const IntroBodiesArt& b = art.bodies;
  const int a = 0x80 - local * 0x80 / kRamp;
  if (a <= 0) return;
  const std::size_t added = out.size();   // the empty quads this makes are dropped; the others' are not touched
  const float s = static_cast<float>(local) * b.fadeStep + 0.5f;
  const IntroPlacedArt& mark = b.corner;
  const std::int32_t y16 = local * kRise16 / kRamp + kBase16;
  const auto scaled = [&](std::int32_t v) { return static_cast<std::int32_t>(static_cast<float>(v) * s); };
  const float x0 = static_cast<float>(kPivotX16 - scaled(mark.x)) / 16.0f, x1 = static_cast<float>(kPivotX16 + scaled(mark.width - mark.x)) / 16.0f;
  const float y0 = static_cast<float>(y16 - scaled(mark.y)) / 8.0f, y1 = static_cast<float>(y16 + scaled(mark.height - mark.y)) / 8.0f;
  const Rgba black{0.0f, 0.0f, 0.0f, std::min(1.0f, static_cast<float>(a) / kFull)};
  const float bandBottom = kBandTop + kBandHeight;
  const float rx0 = std::clamp(x0, 0.0f, kScreenWidth), rx1 = std::clamp(x1, 0.0f, kScreenWidth), ry0 = std::clamp(y0, kBandTop, bandBottom), ry1 = std::clamp(y1, kBandTop, bandBottom);
  // The band round the rectangle: above, below, and to the left and right of it.
  out.push_back(solid(0.0f, kBandTop, kScreenWidth, ry0 - kBandTop, black, Blend2d::Alpha));
  out.push_back(solid(0.0f, ry1, kScreenWidth, bandBottom - ry1, black, Blend2d::Alpha));
  out.push_back(solid(0.0f, ry0, rx0, ry1 - ry0, black, Blend2d::Alpha));
  out.push_back(solid(rx1, ry0, kScreenWidth - rx1, ry1 - ry0, black, Blend2d::Alpha));
  std::vector<Quad2d> shape;
  spriteQuad(art, mark.sprite, x0, y0, x1, y1, a, shape);
  for (Quad2d& q : shape) {
    q.colour.red = q.colour.green = q.colour.blue = 0.0f;
    out.push_back(q);
  }
  out.erase(std::remove_if(out.begin() + static_cast<std::ptrdiff_t>(added), out.end(), [](const Quad2d& q) { return !(q.width > 0.0f) || !(q.height > 0.0f); }), out.end());
}

// The third body, frames 3720 to 5399 (the closing zoom after its first 0x3C0 frames): five panels, the first two sliding up into place, then dimming; all fade out from frame 0x2D0 of it.
void thirdBody(std::uint32_t frame, const MenuIntroArt& art, std::vector<Quad2d>& out) {
  constexpr std::int32_t kStart = 0xE88, kLength = 0x690, kPhase = 0x3C0, kClosingEnd = 0x438, kRise = 0x78, kSlide = 0xF0, kFade = 0x2D0;
  constexpr std::array<std::int32_t, 5> kBegin = {0, 0xF0, 0x1E0, 0x1E0, 0x2D0};
  constexpr std::array<std::int32_t, 2> kFrom = {0x7F0, 0x640}, kTravel = {-0x290, -0x370}, kDimmed = {0x1A, 0x40};
  const std::int32_t t = static_cast<std::int32_t>(frame) - kStart;
  if (t < 0 || t >= kLength) return;
  const IntroBodiesArt& b = art.bodies;
  if (t >= kPhase) {
    if (t < kClosingEnd) closingMask(t - kPhase, art, out);
    return;
  }
  for (std::size_t i = 0; i < kBegin.size(); ++i) {
    const std::int32_t since = t - kBegin[i];
    if (since < 0) break;
    int alpha = since < kRise ? (since << 7) / kRise : 0x80;
    if (i <= 1 && since > kSlide) alpha = chip::blendByte(std::min(1.0f, static_cast<float>(since - kSlide) * b.colourStep), alpha, kDimmed[i]);
    if (i < 4 && t > kFade) alpha = chip::blendByte(static_cast<float>(t - kFade) * b.colourStep, alpha, 0);
    std::int32_t y = b.panels[i].y;
    if (i <= 1 && since < kSlide) y = since * kTravel[i] / kSlide + kFrom[i];
    placedQuad(art, b.panels[i], b.panels[i].x, y, alpha, out);
  }
}

// The fourth body, frames 5400 to 5879: the closing line (a sprite of 256 by 16 at (199, 205): the code's own corners), at full alpha for 0x12D frames and then fading over 0x78.
void fourthBody(std::uint32_t frame, const MenuIntroArt& art, std::vector<Quad2d>& out) {
  constexpr std::int32_t kStart = 0x1518, kLength = 0x1E0, kShown = 0x1A4, kHold = 0x12D, kFade = 0x78;
  constexpr std::uint32_t kCornerLow = 0x7F687870, kCornerHigh = 0x7FE88870;   // the packet's immediates [@ 0x24BFA0]
  const std::int32_t t = static_cast<std::int32_t>(frame) - kStart;
  if (t < 0 || t >= kLength || t >= kShown) return;
  wordsQuad(art, art.bodies.closing, kCornerLow, kCornerHigh, t < kHold ? 0x80 : (kShown - t) * 0x80 / kFade, out);
}

int scanFix(std::uint32_t frame) {
  if (frame < kScanRise) return static_cast<int>(frame) / kScanStep;
  if (frame > kScanFall) return static_cast<int>(kEnd - frame) / kScanStep;
  return kScanHold;
}

int plateAlpha(std::uint32_t frame) {
  const std::int32_t n = static_cast<std::int32_t>(frame) - kPlateStart;
  if (n <= 0) return 0;
  if (n < kPlateRise) return n * 0x80 / kPlateRise;
  if (n < kPlateFall) return 0x80;
  return (kPlateEnd - n) * 0x80 / kPlateOut;
}

}  // namespace

std::vector<IntroGroup> buildIntroLayers(const IntroInput& in, const MenuIntroArt& art) {
  std::vector<IntroGroup> groups;
  if (in.frame >= kEnd) return groups;
  const auto add = [&](std::uint32_t depth, std::vector<Quad2d>&& quads) {
    if (!quads.empty()) groups.push_back({depth, std::move(quads)});
  };

  std::vector<Quad2d> pictures;
  for (const IntroSlotDraw& slot : in.slots) pictureQuads(slot, art, pictures);
  add(kIntroDepthPictures, std::move(pictures));

  // The dimming quad covers the whole screen (`0x2432F0`: X 1728..2368, Y 1936..2160).
  add(kIntroDepthDim, {chip::dimQuad(static_cast<float>(kDimAlpha) / kFull)});

  std::vector<Quad2d> lines;
  const int fix = scanFix(in.frame);
  if (fix > 0) {
    const Rgba colour{kScanRed / 255.0f, kScanGreen / 255.0f, kScanBlue / 255.0f, static_cast<float>(fix) / kFull};
    for (int k = 0; k < kScanLines; ++k) lines.push_back(solid(0.0f, kBandTop + kScanPitch * static_cast<float>(k), kScreenWidth, kScanThickness, colour, Blend2d::Alpha));
  }
  add(kIntroDepthScanLines, std::move(lines));

  add(kIntroDepthBars, {solid(0.0f, 0.0f, kScreenWidth, kBandTop, Rgba{0.0f, 0.0f, 0.0f, 1.0f}, Blend2d::Opaque), solid(0.0f, kBandTop + kBandHeight, kScreenWidth, kScreenHeight - kBandTop - kBandHeight, Rgba{0.0f, 0.0f, 0.0f, 1.0f}, Blend2d::Opaque)});

  const int plate = plateAlpha(in.frame);
  const IntroSpriteArt& window = art.bodies.plate;
  const MenuIntroArt::Picture* sheet = window.picture < art.pictures.size() ? &art.pictures[window.picture] : nullptr;
  if (art.hasBodies && plate > 0 && sheet != nullptr && sheet->texture != kNoTexture && sheet->width != 0 && sheet->height != 0) {
    // The sprite's size is its window's (the corners are whole pixels, the coordinates a half texel in [@ 0x24A9D0]).
    Quad2d q = solid(kPlateX, kPlateY, window.u1 - window.u0, window.v1 - window.v0, Rgba{1.0f, 1.0f, 1.0f, static_cast<float>(plate) / kFull}, Blend2d::Alpha);
    q.u0 = window.u0 / static_cast<float>(sheet->width);
    q.u1 = window.u1 / static_cast<float>(sheet->width);
    q.v0 = window.v0 / static_cast<float>(sheet->height);
    q.v1 = window.v1 / static_cast<float>(sheet->height);
    q.texture = sheet->texture;
    q.filter = Filter2d::Linear;
    add(kIntroDepthPlate, {q});
  }

  if (art.hasBodies) {
    std::vector<Quad2d> first, others;
    firstBody(in.frame, art, first);
    secondBody(in.frame, art, others);
    thirdBody(in.frame, art, others);
    fourthBody(in.frame, art, others);
    add(kIntroDepthFirstBody, std::move(first));
    add(kIntroDepthBodies, std::move(others));
  }

  // The fade box: white added over the band, `boxAlpha / 128` of it (the alpha is above 0x80 for most of its life: the band goes white).
  // The box is untextured: its grey is the vertex colour as it is (0x80 of 255), added `boxAlpha / 128` times, the alpha held at one (the stock frames show half grey, not white, where it goes above: 6554 of the
  // walk W11, the oracle's frame at 5407 of the show) [observed; the clamp is assumed from it].
  if (in.boxAlpha > 0) {
    constexpr float kBoxGrey = 0x80 / 255.0f;
    add(kIntroDepthBox, {solid(0.0f, kBandTop, kScreenWidth, kBandHeight, Rgba{kBoxGrey, kBoxGrey, kBoxGrey, std::min(1.0f, static_cast<float>(in.boxAlpha) / kFull)}, Blend2d::Additive)});
  }

  if (in.cursorAlpha > 0) {
    const float alpha = std::min(1.0f, static_cast<float>(in.cursorAlpha) / kFull);
    const float y = static_cast<float>(in.cursorY);
    add(kIntroDepthCursor, {solid(in.cursorX, y, kCursorWidth, kCursorHeight, Rgba{kCursorDark, kCursorDark, kCursorDark, alpha}, Blend2d::Alpha),
                            solid(in.cursorX - 1.0f, y - 1.0f, kCursorWidth, kCursorHeight, Rgba{kCursorLight, kCursorLight, kCursorLight, alpha}, Blend2d::Alpha)});
  }
  return groups;
}

}  // namespace kamata::render::menu
