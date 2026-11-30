#include "render/menu/menu_ending_cards.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>

#include "core/convert.h"
#include "render/menu/chip_space.h"
#include "view/ending_helpers.h"

namespace kamata::render::menu {

namespace {

float real(std::uint32_t bits) { return std::bit_cast<float>(bits); }

// The chip's sixteenths to the layer. [observed @ 0x2432F0: the screen is X 0x6C00 to 0x9400, Y 0x7900 to 0x8700.]
using chip::kLayerHeight;
using chip::kLayerWidth;
using chip::layerX;
using chip::layerY;

// The scissor `0xC90016027F0000` of the letters, the glow and the beams: rows 22 to 201 of the field, two layer rows each. [code @ 0x246A58]
constexpr float kScissorTop = 44.0f, kScissorBottom = 404.0f;

// The game's float to integer (`0x2D2C40`).
std::int32_t toInteger(float value) { return core::softFloatToInt32(value); }

struct Texel {
  float u, v;
};
Texel texelOf(std::uint32_t word) { return {static_cast<float>(word & 0x3FFFu) / 16.0f, static_cast<float>((word >> 16) & 0x3FFFu) / 16.0f}; }

// The cell of the texture word's block and palette that holds both texel corners.
const EndingCardTexture* cellOf(const MenuEndingCardsArt& art, std::uint64_t texture, Texel first, Texel second) {
  const std::uint32_t block = static_cast<std::uint32_t>(texture & 0x3FFFu), palette = static_cast<std::uint32_t>((texture >> 37) & 0x3FFFu);
  const auto inside = [](const EndingCardTexture& c, Texel t) {
    constexpr float kHalfTexel = 0.5f;   // a corner sits half a texel past the edge (0.5 to size + 0.5)
    return t.u >= static_cast<float>(c.x) - kHalfTexel && t.u <= static_cast<float>(c.x + c.width) + kHalfTexel && t.v >= static_cast<float>(c.y) - kHalfTexel && t.v <= static_cast<float>(c.y + c.height) + kHalfTexel;
  };
  for (const EndingCardTexture& c : art.textures)
    if (c.block == block && c.palette == palette && c.texture != kNoTexture && inside(c, first) && inside(c, second)) return &c;
  return nullptr;
}

// A textured sprite between two corners of the chip's sixteenths (the second corner's texel the second corner's), colour 1 at `grey` and `alpha`, added. Nothing when the art lacks the picture.
std::optional<Quad2d> sprite(const MenuEndingCardsArt& art, std::uint64_t texture, std::uint32_t uvFirst, std::uint32_t uvSecond, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, float grey, float alpha, std::size_t* missing) {
  const Texel a = texelOf(uvFirst), b = texelOf(uvSecond);
  const EndingCardTexture* cell = cellOf(art, texture, a, b);
  if (cell == nullptr || cell->width == 0 || cell->height == 0) {
    if (missing != nullptr) ++*missing;   // the art lacks the picture the sprite names
    return std::nullopt;
  }
  Quad2d q;
  q.x = layerX(static_cast<float>(x0));
  q.y = layerY(static_cast<float>(y0));
  q.width = static_cast<float>(x1 - x0) / 16.0f;
  q.height = 2.0f * static_cast<float>(y1 - y0) / 16.0f;
  const float w = static_cast<float>(cell->width), h = static_cast<float>(cell->height);
  q.u0 = (a.u - static_cast<float>(cell->x)) / w;
  q.v0 = (a.v - static_cast<float>(cell->y)) / h;
  q.u1 = (b.u - static_cast<float>(cell->x)) / w;
  q.v1 = (b.v - static_cast<float>(cell->y)) / h;
  q.texture = cell->texture;
  q.colour = Rgba{grey, grey, grey, alpha};
  q.blend = Blend2d::Additive;
  q.filter = Filter2d::Linear;   // TEX1_2 = 0x60
  return q;
}

// The scissor: the part of the quad inside the rows, its texture coordinates cut with it. False when nothing is left.
bool clipRows(Quad2d& q) {
  if (q.height < 0.0f) {
    q.y += q.height;
    q.height = -q.height;
    std::swap(q.v0, q.v1);
  }
  if (q.width < 0.0f) {
    q.x += q.width;
    q.width = -q.width;
    std::swap(q.u0, q.u1);
  }
  const float top = std::max(q.y, kScissorTop), bottom = std::min(q.y + q.height, kScissorBottom);
  if (!(top < bottom) || q.height <= 0.0f) return false;
  const float v0 = q.v0 + (q.v1 - q.v0) * (top - q.y) / q.height, v1 = q.v0 + (q.v1 - q.v0) * (bottom - q.y) / q.height;
  q.v0 = v0, q.v1 = v1;
  q.y = top;
  q.height = bottom - top;
  return true;
}

// A one-pixel line of the chip as a quad: a vertical one a layer column wide, a horizontal one a row of the field (two layer rows), its pixel at the integer coordinate (the chip's pixel centres).
Quad2d verticalLine(float x, Rgba colour, Blend2d blend) {
  Quad2d q;
  q.x = x;
  q.y = 0.0f;
  q.width = 1.0f;
  q.height = kLayerHeight;
  q.colour = colour;
  q.blend = blend;
  return q;
}

std::uint32_t lerpByte(std::uint32_t a, std::uint32_t b, float f) { return static_cast<std::uint32_t>(chip::blendByte(f, static_cast<int>(a), static_cast<int>(b))); }

}  // namespace


std::optional<Quad2d> endingFade(std::int32_t alpha) {
  if (alpha <= 0) return std::nullopt;
  return chip::dimQuad(static_cast<float>(alpha) / 128.0f);
}

std::vector<Quad2d> endingLetters(const MenuEndingCardsArt& art, std::uint32_t tick, std::uint32_t length, std::uint32_t record, std::size_t* missing) {
  constexpr std::uint32_t kRecordBytes = 0x28;
  constexpr std::uint32_t kShrink = 0x3DCCCCCD;   // the tenth the second picture loses (gp-0x72F4 = 0x33337C)
  std::vector<Quad2d> out;
  if (!art.enabled) return out;
  if (record < art.recordBase || (record - art.recordBase) % kRecordBytes != 0 || (record - art.recordBase) / kRecordBytes >= art.records.size()) {
    if (missing != nullptr) ++*missing;   // a record address the art does not know: the screen and the host disagree about the table
    return out;
  }
  const EndingCardRecordArt& r = art.records[(record - art.recordBase) / kRecordBytes];
  const float f = static_cast<float>(static_cast<std::int32_t>(tick)) / static_cast<float>(length != 0 ? static_cast<std::int32_t>(length) : 1);
  std::int32_t at[4];
  for (int i = 0; i < 4; ++i) at[i] = toInteger(static_cast<float>(r.rect[i]) + static_cast<float>(r.change[i]) * f);   // the vector unit's itof, multiply, add, ftoi
  const std::int32_t cx = at[0] + 0x8000, cy = at[1] + 0x8000;
  std::int32_t w = at[2], h = at[3];
  const std::int32_t shrinkW = toInteger(static_cast<float>(w) * real(kShrink)), shrinkH = toInteger(static_cast<float>(h) * real(kShrink));
  for (int i = 0; i < 2; ++i) {
    // The colour word 0x802A2A2A: 0x2A of 0x80 on each channel, alpha 1.
    if (auto q = sprite(art, r.texture, r.uvFirst, r.uvSecond, cx - w, cy - h, cx + w, cy + h, 42.0f / 128.0f, 1.0f, missing); q && clipRows(*q)) out.push_back(*q);
    w -= shrinkW;
    h -= shrinkH;
  }
  return out;
}

std::vector<Quad2d> endingFirstCard(const MenuEndingCardsArt& art, std::uint32_t tick, std::size_t* missing) {
  constexpr std::int32_t kLogoX = 0x900, kLogoY = 0x640, kLineX = 0x14A0, kLineY = 0x700;
  constexpr std::uint32_t kPulseFirst = 0x10, kPulsePeriod = 0x38, kPulseHalf = 0x1C;
  std::vector<Quad2d> out;
  if (!art.enabled) return out;
  const std::int32_t t = static_cast<std::int32_t>(tick);
  if (t - static_cast<std::int32_t>(kPulseFirst) > 0) {   // the logo blinks: its alpha rises and falls between 0 and 0x80 every 0x38 ticks
    const std::int32_t phase = (t - static_cast<std::int32_t>(kPulseFirst)) % static_cast<std::int32_t>(kPulsePeriod);
    const std::int32_t distance = phase < static_cast<std::int32_t>(kPulseHalf) + 1 ? phase : static_cast<std::int32_t>(kPulsePeriod) - phase;
    const std::int32_t alpha = (distance << 7) / static_cast<std::int32_t>(kPulseHalf);
    const EndingStripArt& s = art.strips[0];
    const std::int32_t x = kLogoX + chip::kOriginXSixteenths, y = kLogoY + chip::kOriginYSixteenths;
    if (auto q = sprite(art, s.texture, s.uvFirst, s.uvSecond, x, y, x + s.width, y + s.height, 1.0f, static_cast<float>(alpha) / 128.0f, missing)) out.push_back(*q);
  }
  // The line of text, grown from its pivot: the scales of the opening ticks (the game's constants at 0x333348 to 0x33336C).
  float scaleX = 1.0f, scaleY = 1.0f;
  std::int32_t alpha = 0x80;
  if (t < 0x10) {
    const float n = static_cast<float>(t);
    if (t < 10) {
      scaleY = n * real(0xBC1374BD) + real(0x3C23D70A);   // -0.009 and 0.01
      scaleX = n * real(0xBECCCCCD) + 5.0f;               // -0.4
    } else if (t < 12) {
      const float m = n - 10.0f;
      scaleY = m * real(0x3F0CCCCD) + real(0x3DCCCCCD);   // 0.55 and 0.1
      scaleX = m * real(0xBDCCCCCD) + 1.0f;               // -0.1
    } else {
      const float m = n - 12.0f;
      scaleY = m * real(0xBD4CCCD0) + real(0x3F99999A);   // -0.05 and 1.2
      scaleX = m * real(0x3D4CCCCC) + real(0x3F4CCCCD);   // 0.05 and 0.8
    }
    alpha = t * 6;
  }
  const EndingStripArt& s = art.strips[1];
  const std::int32_t pivotX = toInteger(static_cast<float>(s.pivotX) * scaleX), pivotY = toInteger(static_cast<float>(s.pivotY) * scaleY);
  const std::int32_t restX = toInteger(static_cast<float>(s.width - s.pivotX) * scaleX), restY = toInteger(static_cast<float>(s.height - s.pivotY) * scaleY);
  if (auto q = sprite(art, s.texture, s.uvFirst, s.uvSecond, kLineX - (pivotX - chip::kOriginXSixteenths), kLineY - (pivotY - chip::kOriginYSixteenths), kLineX + restX + chip::kOriginXSixteenths, kLineY + restY + chip::kOriginYSixteenths, 1.0f, static_cast<float>(alpha) / 128.0f, missing)) out.push_back(*q);
  return out;
}

std::vector<Quad2d> endingSecondCard(const MenuEndingCardsArt& art, std::uint32_t tick, std::size_t* missing) {
  constexpr std::int32_t kLength = 0x21C, kLineMax = 0x168;
  std::vector<Quad2d> out;
  if (!art.enabled) return out;
  const std::int32_t t = static_cast<std::int32_t>(tick);
  const float grow = static_cast<float>(t) * real(0x3A422E45) + real(0x3F19999A);   // 1/1350 a tick from 0.6
  for (const EndingCrewPieceArt& p : art.crew) {
    const std::int32_t x = p.x + (p.dx * t) / kLength + chip::kOriginXSixteenths, y = p.y + (p.dy * t) / kLength + chip::kOriginYSixteenths;
    const std::int32_t w = toInteger(grow * static_cast<float>(p.width)), h = toInteger(grow * static_cast<float>(p.height));
    if (auto q = sprite(art, art.crewTexture, p.uvFirst, p.uvSecond, x, y - h, x + w, y, 1.0f, 1.0f, missing)) out.push_back(*q);
  }
  // The line under them: from the left, growing both ways, rising, its grey from 0x40 to 0x80 over the first 0x168 ticks.
  const std::int32_t centre = (t * 0x780) / kLength + 0x7790, half = (t * 0x1500) / kLength, row = (t * -0xE0) / kLength + 0x8138;
  const float f = static_cast<float>(std::min(t, kLineMax)) * real(0x3B360B61);
  const float grey = static_cast<float>(lerpByte(0x40, 0x80, f)) / 255.0f;
  Quad2d line;
  line.x = layerX(static_cast<float>(centre - half));
  line.y = layerY(static_cast<float>(row));
  line.width = static_cast<float>(2 * half) / 16.0f;
  line.height = 2.0f;
  line.colour = Rgba{grey, grey, grey, 1.0f};
  line.blend = Blend2d::Additive;
  out.push_back(line);
  return out;
}

std::vector<Quad2d> endingTicker(const MenuEndingCardsArt& art, std::uint32_t tick, std::size_t* missing) {
  constexpr double kSpeed = 11.292238596491227;   // texel sixteenths a tick (the double 0x402695A04C1D1E16)
  constexpr std::uint32_t kWrap = 0x2000, kSpan = 0x1E14, kFirstV = 0x108, kLastV = 0x208, kFade = 0x78;
  constexpr std::int32_t kLeft = 0x7240, kRight = 0x8DC0, kTop = 0x7FC0, kBottom = 0x8040;
  std::vector<Quad2d> out;
  if (!art.enabled) return out;
  const std::int32_t alpha = tick < kFade ? static_cast<std::int32_t>((tick << 7) / kFade) : 0x80;
  const std::uint32_t first = static_cast<std::uint32_t>(static_cast<std::int64_t>(static_cast<double>(tick) * kSpeed)) & (kWrap - 1);   // a 512-texel texture that repeats
  const std::uint32_t last = first + kSpan;
  const auto piece = [&](std::uint32_t u0, std::uint32_t u1, std::int32_t x0, std::int32_t x1) {
    if (auto q = sprite(art, art.tickerTexture, u0 | kFirstV << 16, u1 | kLastV << 16, x0, kTop, x1, kBottom, 1.0f, static_cast<float>(alpha) / 128.0f, missing)) out.push_back(*q);
  };
  if (last <= kWrap) {
    piece(first, last, kLeft, kRight);
  } else {   // the strip crosses the texture's edge: the rest of the text, then its start again
    const std::int32_t cut = kLeft + static_cast<std::int32_t>((static_cast<std::int64_t>(kRight - kLeft) * (kWrap - first)) / kSpan);
    piece(first, kWrap, kLeft, cut);
    piece(0, last - kWrap, cut, kRight);
  }
  return out;
}

std::vector<Quad2d> endingGlow(const MenuEndingCardsArt& art) {
  constexpr float kTexelsWide = 249.5625f, kTexelsHigh = 189.4375f;   // the sprite's second texel 0x0BD70F99 (sixteenths) over the screen
  constexpr float kSheetWidth = 256.0f, kSheetHeight = 192.0f;
  std::vector<Quad2d> out;
  if (!art.enabled || art.glow == kNoTexture) return out;
  Quad2d q;
  q.width = kLayerWidth;
  q.height = kLayerHeight;
  q.u1 = kTexelsWide / kSheetWidth;
  q.v1 = kTexelsHigh / kSheetHeight;
  q.texture = art.glow;
  q.colour = Rgba{0.0f, 0.0f, 0.0f, 1.0f};
  q.blend = Blend2d::Scale;
  q.filter = Filter2d::Linear;
  if (clipRows(q)) out.push_back(q);
  return out;
}

std::vector<Quad2d> endingBeams(std::uint32_t tick) {
  constexpr std::int32_t kOffsets[8] = {-0x6E0, -0x2E0, -0x1A0, 0xA00, 0x16A0, 0x1F00, 0x2DC0, 0x32C0};   // the lines' places from the centre, sixteenths
  constexpr std::int32_t kCentre = 0x6FA0, kConverge = 0x3C, kSpreadFrom = 0x2DD3;
  constexpr float kBrighten = 1.0f + 0xD0 / 128.0f;   // Cd * (1 + As) with As = 0xD0 / 128
  std::vector<Quad2d> out;
  const std::int32_t t = static_cast<std::int32_t>(tick);
  const auto place = [&](std::int32_t scale) {   // (offset * scale) >> 12, rounded toward zero as the game's code does
    std::array<float, 8> x{};
    for (std::size_t i = 0; i < 8; ++i) {
      const std::int32_t v = kOffsets[i] * scale;
      x[i] = layerX(static_cast<float>(((v < 0 ? v + 0xFFF : v) >> 12) + kCentre));
    }
    return x;
  };
  const auto add = [&](Quad2d q) {
    if (q.x + q.width <= 0.0f || q.x >= kLayerWidth) return;
    if (clipRows(q)) out.push_back(q);
  };
  if (t < kConverge) {   // eight lines closing on the centre, each making what is under it 2.625 times as bright: two draws of the square root (a factor of at most 2 each)
    const float each = std::sqrt(kBrighten) / 2.0f;
    for (const float x : place(((kConverge - t) * 0x1000) / kConverge)) {
      for (int pass = 0; pass < 2; ++pass) add(verticalLine(x, Rgba{0.0f, 0.0f, 0.0f, each}, Blend2d::Scale));
    }
  } else if (t < kSpreadFrom) {   // one white line at the centre
    add(verticalLine(layerX(static_cast<float>(kCentre)), Rgba{1.0f, 1.0f, 1.0f, 1.0f}, Blend2d::Additive));
  } else {   // eight lines spreading out, their grey fading to nothing over 60 ticks
    const std::int32_t n = t - (kSpreadFrom - 1);
    const float f = static_cast<float>(n) * real(0x3C888889);
    const float grey = static_cast<float>(lerpByte(0x80, 0x00, f)) / 255.0f;
    for (const float x : place((n * 0x1000) / kConverge)) add(verticalLine(x, Rgba{grey, grey, grey, 1.0f}, Blend2d::Additive));
  }
  return out;
}

}  // namespace kamata::render::menu
