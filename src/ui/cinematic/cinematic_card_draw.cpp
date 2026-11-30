#include "ui/cinematic/cinematic_card_draw.h"

#include <cmath>

#include "core/convert.h"
#include "core/rotation.h"
#include "core/trig.h"
#include "ui/cinematic/cinematic_projection.h"

namespace kamata::ui {
namespace {

using view::CinematicCardBlend;
using view::CinematicCardPrimitive;
using view::CinematicCardShape;
using view::CinematicCardSource;
using view::CinematicCardVertex;

constexpr std::int32_t kWindowLeft = 0x6C00, kWindowTop = 0x7900;   // the chip's words of the screen's corner (the offset 1728, 1936, 12.4 fixed point)
constexpr std::int32_t kGridColumns = 15, kGridRows = 22;
constexpr std::int32_t kGuardBand = 1024;                    // the grid's clip window: the offset 2048 and 1024 either way, the chip's guard band

// A colour word of the game (red in the low byte, the alpha in the top one) as the bytes.
std::array<std::uint8_t, 4> colourOf(std::uint32_t word) {
  return {static_cast<std::uint8_t>(word), static_cast<std::uint8_t>(word >> 8), static_cast<std::uint8_t>(word >> 16), static_cast<std::uint8_t>(word >> 24)};
}

// The game builds a vertex's word as `(long)x | (long)y << 16` of two ints (sign extended) and the chip takes the low 16 bits of each field; a texel's word the same with 14 bits.
std::uint64_t packWord(std::int32_t a, std::int32_t b) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(a)) | (static_cast<std::uint64_t>(static_cast<std::int64_t>(b)) << 16); }
// The grid's packets hold the two fields in separate words, so a negative one does not touch the other.
std::uint64_t fieldsWord(std::int32_t a, std::int32_t b) { return static_cast<std::uint64_t>(static_cast<std::uint16_t>(a)) | (static_cast<std::uint64_t>(static_cast<std::uint16_t>(b)) << 16); }
float placeX(std::uint64_t word) { return static_cast<float>(static_cast<std::int32_t>(word & 0xFFFFu) - kWindowLeft) / 16.0f; }
float placeY(std::uint64_t word) { return static_cast<float>(static_cast<std::int32_t>((word >> 16) & 0xFFFFu) - kWindowTop) / 8.0f; }
float texelU(std::uint64_t word) { return static_cast<float>(word & 0x3FFFu) / 16.0f; }
float texelV(std::uint64_t word) { return static_cast<float>((word >> 16) & 0x3FFFu) / 16.0f; }

CinematicCardVertex vertexOf(std::uint64_t place, std::uint64_t texel, std::uint32_t colour, bool kick = true) {
  CinematicCardVertex v;
  v.x = placeX(place);
  v.y = placeY(place);
  v.u = texelU(texel);
  v.v = texelV(texel);
  v.colour = colourOf(colour);
  v.kick = kick;
  return v;
}

// `0x2CA360`: the inverse of a rotation with a shift: the transposed rotation and the shift carried through it and negated.
core::Mat4 invertedView(const core::Mat4& m) {
  core::Mat4 out;
  out.row[0] = {m.row[0].x, m.row[1].x, m.row[2].x, 0.0f};
  out.row[1] = {m.row[0].y, m.row[1].y, m.row[2].y, 0.0f};
  out.row[2] = {m.row[0].z, m.row[1].z, m.row[2].z, 0.0f};
  const core::Vec4 t = m.row[3];
  const auto lane = [&](float a, float b, float c) { return 0.0f - (((a * t.x) + (b * t.y)) + (c * t.z)); };
  out.row[3] = {lane(out.row[0].x, out.row[1].x, out.row[2].x), lane(out.row[0].y, out.row[1].y, out.row[2].y), lane(out.row[0].z, out.row[1].z, out.row[2].z), t.w};
  return out;
}

// A point as the chip's 12.4 integers after the divide by w (x and y with the window's centre 2048 in them; z for the sign test).
struct Projected {
  std::int32_t x = 0, y = 0, z = 0;
};

// `0x2CACF8`: the point through the matrix, the divide by w and the chip's 12.4 words (x and y with the centre 2048 in them, z scaled by 16 too).
Projected project(const core::Mat4& m, const core::Vec4& v) {
  const core::Vec4 r = core::transform(m, v);
  const float inverse = 1.0f / r.w;
  return {core::truncateToInt32((r.x * inverse) * 16.0f), core::truncateToInt32((r.y * inverse) * 16.0f), core::truncateToInt32((r.z * inverse) * 16.0f)};
}

// The grid's `vclip` against 1024: a point further than that from the centre 2048 in either direction.
bool outside(const Projected& p) {
  const float x = static_cast<float>(p.x) / 16.0f + (-2048.0f), y = static_cast<float>(p.y) / 16.0f + (-2048.0f);
  const float limit = static_cast<float>(kGuardBand);
  return x > limit || x < -limit || y > limit || y < -limit;
}

}  // namespace

CardDraw::CardDraw(const CinematicCardWords& words, std::uint32_t field) : words_(words), field_(static_cast<std::int32_t>(field)) {}

void CardDraw::gradient(std::uint32_t top, std::uint32_t bottom) {
  CinematicCardPrimitive p;
  p.shape = CinematicCardShape::Strip;
  const std::uint32_t colours[4] = {top, top, bottom, bottom};
  const std::uint64_t places[4] = {0x7A706C00, 0x7A709400, 0x87006C00, 0x87009400};
  for (int i = 0; i < 4; ++i) p.vertices.push_back(vertexOf(places[i], 0, colours[i]));
  out_.push_back(std::move(p));
}

void CardDraw::fade(std::uint32_t colour) {
  CinematicCardPrimitive p;
  p.shape = CinematicCardShape::Sprite;
  p.blend = CinematicCardBlend::Subtractive;
  p.vertices.push_back(vertexOf(0x79006C00, 0, colour));
  p.vertices.push_back(vertexOf(0x87009400, 0, colour));
  out_.push_back(std::move(p));
}

void CardDraw::bars(std::int32_t n, std::uint32_t colour) {
  for (std::int32_t i = 0; i < n; ++i) {
    CinematicCardPrimitive p;
    p.shape = CinematicCardShape::Sprite;
    p.blend = CinematicCardBlend::Normal;
    p.source = CinematicCardSource::PreviousFrame;
    p.vertices.push_back(vertexOf(packWord(0x6BE0, field_ + 0x78F0), 0x80008, colour));
    p.vertices.push_back(vertexOf(packWord(0x93E0, field_ + 0x86F0), 0xE082808, colour));
    out_.push_back(std::move(p));
  }
}

void CardDraw::pictures(float even, float yScale, const std::vector<CinematicCardPicture>& table, std::uint32_t colour) {
  for (const CinematicCardPicture& e : table) {
    const float since = even - static_cast<float>(e.threshold);
    if (!(0.0f < since)) continue;
    const core::Vec4 scale = scaleOfPicture(since, yScale);
    const std::int32_t cx = core::softFloatToInt32(yScale * static_cast<float>(static_cast<std::int32_t>(e.cx) - 0x8000));
    const std::int32_t cy = core::softFloatToInt32(yScale * static_cast<float>(static_cast<std::int32_t>(e.cy) - 0x8010));
    const std::int32_t x1 = (cx + 0x8000) - core::softFloatToInt32(scale.x * static_cast<float>(e.left));
    const std::int32_t y1 = (cy + 0x8010) - core::softFloatToInt32(scale.y * static_cast<float>(e.top));
    const std::int32_t x2 = cx + 0x8000 + core::softFloatToInt32(scale.x * static_cast<float>(e.du - e.left));
    const std::int32_t y2 = cy + 0x8010 + core::softFloatToInt32(scale.y * static_cast<float>(e.dv - e.top));
    sprite(e, packWord(x1, y1), packWord(x2, y2), colour);
  }
}

void CardDraw::picture(float scaleX, float scaleY, const CinematicCardPicture& e, std::uint32_t colour, std::int32_t shiftX, std::int32_t shiftY) {
  const std::int32_t cy = ((static_cast<std::int32_t>(e.cy) + shiftY) >> 1) + 0x7A70;
  const std::int32_t cx = static_cast<std::int32_t>(e.cx) + shiftX + kWindowLeft;
  const std::int32_t w1 = core::softFloatToInt32(scaleX * static_cast<float>(e.left));
  const std::int32_t h1 = core::softFloatToInt32(scaleY * static_cast<float>(e.top));
  const std::int32_t w2 = core::softFloatToInt32(scaleX * static_cast<float>(e.du - e.left));
  const std::int32_t h2 = core::softFloatToInt32(scaleY * static_cast<float>(e.dv - e.top));
  sprite(e, packWord(cx - w1, cy - (h1 >> 1)), packWord(cx + w2, cy + (h2 >> 1)), colour);
}

void CardDraw::grid(const GridSetup& setup, const CinematicCardPicture& block, float scale, float offset, std::int32_t counter, std::uint32_t colour) {
  const core::Mat4 clip = clipMatrix(setup);
  const std::int32_t shorts[4] = {block.u, block.v, block.du, block.dv};   // the block's four halfwords: the corner and the size of the region the cells show
  float columnX = offset + (-640.0f);
  for (std::int32_t column = 0; column < kGridColumns; ++column) {
    CinematicCardPrimitive strip;
    strip.shape = CinematicCardShape::Strip;
    strip.blend = blend_;
    strip.source = CinematicCardSource::Picture;
    strip.picture = block.picture;
    const float xa = columnX;
    const float xb = xa + words_.columnStep;
    columnX = xb;
    float y = words_.gridTop;
    const std::int32_t uA = shorts[0] + 0x20, uB = shorts[0] + shorts[2] - 0x20;
    std::int32_t pending = 3;   // the bits of the last rows' points that cannot draw: two for the row before, then the row's own two
    for (std::int32_t row = 0; row < kGridRows; ++row) {
      const Projected a = project(clip, ripple({xa, y, 0.0f, 1.0f}, scale, counter));
      const Projected b = project(clip, ripple({xb, y, 0.0f, 1.0f}, scale, counter));
      const std::int32_t v = (row & 1) == 0 ? shorts[1] + 0x50 : shorts[1] + shorts[3] - 0x50;
      if (a.z < 0 || outside(a)) pending |= 4;
      if (b.z < 0 || outside(b)) pending |= 8;
      const bool kickA = (pending & 7) == 0, kickB = (pending & 0xE) == 0;
      pending >>= 2;
      strip.vertices.push_back(vertexOf(fieldsWord(a.x, a.y), fieldsWord(uA, v), colour, kickA));
      strip.vertices.push_back(vertexOf(fieldsWord(b.x, b.y), fieldsWord(uB, v), colour, kickB));
      y = y + words_.rowStep;
    }
    out_.push_back(std::move(strip));
  }
}

// One picture of a table as a sprite with its own picture and the pass's colour.
void CardDraw::sprite(const CinematicCardPicture& e, std::uint64_t first, std::uint64_t second, std::uint32_t colour) {
  CinematicCardPrimitive p;
  p.shape = CinematicCardShape::Sprite;
  p.blend = blend_;
  p.source = CinematicCardSource::Picture;
  p.picture = e.picture;
  p.vertices.push_back(vertexOf(first, packWord(e.u, e.v), colour));
  p.vertices.push_back(vertexOf(second, packWord(e.u + e.du, e.v + e.dv), colour));
  out_.push_back(std::move(p));
}

// `0x244288`: how large a picture is `since` ticks after it came on: four blocks of the executable's table blended along the way, then all four lanes times `yScale`.
core::Vec4 CardDraw::scaleOfPicture(float since, float yScale) const {
  const auto block = [&](int i) { return core::Vec4{words_.sizeTable[4 * i], words_.sizeTable[4 * i + 1], words_.sizeTable[4 * i + 2], words_.sizeTable[4 * i + 3]}; };
  core::Vec4 v;
  if (since >= 20.0f) {
    v = block(3);
  } else {
    int i = 1;
    if (!(since < block(1).w)) {
      i = 2;
      while (i < 3 && !(since < block(i).w)) ++i;
    }
    const float t = (block(i).w - since) / block(i).z;
    v = core::blend(block(i - 1), block(i), t);
  }
  return core::scale(v, yScale);
}

// `0x243540`'s projection (`0x2CAA08`: the lens 200, the x scale 1, the y scale 0.25, the planes 1 and the executable's far plane, the depth range 1 to the executable's), then the view of the card's turn and shift inverted
// (`0x2CA7C0`, `0x2CA498`, `0x2CA360`) in front of it (`0x2CA250`).
core::Mat4 CardDraw::clipMatrix(const GridSetup& setup) const {
  constexpr float kLens = 200.0f, kXScale = 1.0f, kYScale = 0.25f, kNear = 1.0f, kDepthMin = 1.0f;
  const core::Mat4 projection = cinematicProjectionMatrix({kLens, kXScale, kYScale, kNear, words_.farPlane, kDepthMin, words_.depthMax});
  core::Mat4 view = core::identity();
  view = core::rotateRows(core::rotationZ(setup.rotation.z), view);
  view = core::rotateRows(core::rotationY(setup.rotation.y), view);
  view = core::rotateRows(core::rotationX(setup.rotation.x), view);
  view = invertedView(core::translated(view, setup.translation));
  core::Mat4 clip;
  for (int i = 0; i < 4; ++i) clip.row[i] = core::transform(projection, view.row[i]);
  return clip;
}

// `0x243100`: the point scaled about the origin (x, y, z), then lifted to a depth that rises and falls with its distance from the origin and flattens as `counter` grows.
core::Vec4 CardDraw::ripple(core::Vec4 p, float scale, std::int32_t counter) const {
  p.x = p.x * scale;
  p.y = p.y * scale;
  p.z = p.z * scale;
  const float distance = std::sqrt(p.x * p.x + p.y * p.y);
  float angle = distance * words_.waveSlope;
  if (words_.waveLimit < angle) angle = words_.waveLimit;
  const float height = core::gameCos(angle);
  const float amplitude = 180.0f - static_cast<float>(counter) * words_.waveDamp;
  p.z = height * amplitude + 300.0f;
  p.w = 1.0f;
  return p;
}

}  // namespace kamata::ui
