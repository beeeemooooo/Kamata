#include "render/frontend/title_build.h"

#include <algorithm>
#include <string>
#include <utility>

#include "render/frontend/screen_sprite.h"

namespace kamata::render {
namespace {

using Result = core::Outcome<ScreenDraw>;

// The chip's coordinates of the screen's top left corner, in sixteenths (of a pixel across, of a field line down), and the rows of the picture a field line is.
constexpr std::int32_t kChipOffsetX = 0x6C00, kChipOffsetY = 0x7900;
constexpr float kRowsPerLine = 2.0f;
constexpr float kAlphaOne = 128.0f;   // the chip's 0x80

float screenX(std::int32_t chip) { return static_cast<float>(chip - kChipOffsetX) / 16.0f; }
float screenY(std::int32_t chip) { return static_cast<float>(chip - kChipOffsetY) / 16.0f * kRowsPerLine; }

// The rows the chip's scissor leaves to the glows (`0x2496B0`'s SCISSOR word: field lines 23 to 204, both drawn).
constexpr float kGlowClipTop = 46.0f, kGlowClipBottom = 410.0f;

// The grid's small target (`0x249A30`): 16 x 16 pixels, alpha 0xB0, with a line of alpha 0x68 every fourth pixel both ways.
constexpr std::uint32_t kGridCells = 16, kGridLineEvery = 4;
constexpr std::uint32_t kGridCellAlpha = 0xB0, kGridLineAlpha = 0x68;

std::uint32_t gridCell(std::int32_t column, std::int32_t row) {
  const std::uint32_t x = static_cast<std::uint32_t>(column) & (kGridCells - 1), y = static_cast<std::uint32_t>(row) & (kGridCells - 1);   // the texture repeats
  return (x % kGridLineEvery == 0 || y % kGridLineEvery == 0) ? kGridLineAlpha : kGridCellAlpha;
}

// The letterbox bars (`0x249E48`): black, whole from the screen's edge to the bar's solid line and falling to nothing at its edge line.
void addBars(ScreenDraw& draw) {
  for (const view::TitleBar& bar : view::kTitleBars) {
    const bool top = bar.solidLine < bar.edgeLine;
    draw.quads.push_back(top ? screenFill(0.0f, 0.0f, kScreenWidth, bar.solidLine, 0.0f, 0.0f, 0.0f, 1.0f) : screenFill(0.0f, bar.solidLine, kScreenWidth, kScreenHeight, 0.0f, 0.0f, 0.0f, 1.0f));
    ScreenQuad ramp = screenFill(0.0f, std::min(bar.solidLine, bar.edgeLine), kScreenWidth, std::max(bar.solidLine, bar.edgeLine), 0.0f, 0.0f, 0.0f, 1.0f);
    // The corners of the edge line have no alpha: the top bar's are the lower pair, the bottom bar's the upper.
    ramp.corners[top ? 2 : 0].alpha = 0.0f;
    ramp.corners[top ? 3 : 1].alpha = 0.0f;
    draw.quads.push_back(ramp);
  }
}

// The game's colour blend `0x242F50` for one channel: from `from` towards `to` by `t`, held to a byte and cut to a whole number.
float blendChannel(float from, float to, float t) {
  const float value = from + (to - from) * t;
  return static_cast<float>(static_cast<std::int32_t>(std::min(std::max(value, 0.0f), 255.0f)));
}

// The two glows (`0x2496B0(phase, scroll)`): each is four nested rectangles about a centre, every one four sprites that read the layer's 16 x 16 colour picture from its last texel at the centre to its
// first at the corner, added by the alpha 0x30. The first layer comes in over the first 60 phases and leaves over the 30 before 885; the second comes in over the 30 after 870 and leaves over the 60
// after 1740. Their brightness is the colour's three channels; the centres slide with half the scroll.
constexpr float kGlowAlpha = 48.0f / kAlphaOne;              // 0x30
constexpr float kGlowFull = 128.0f;                         // 0x80, the colour's channels when the layer is whole
constexpr float kPerSixty = 1.0f / 60.0f, kPerThirty = 1.0f / 30.0f;   // the game's two literals (0x333388, 0x33338C)
constexpr std::int32_t kGlowRings = 4;
constexpr std::int32_t kGlowHalfWidth = 0x2440, kGlowHalfHeight = 0xB40;         // the outermost ring, in the chip's sixteenths
constexpr float kGlowWidthStep = 1856.0f, kGlowHeightStep = 576.0f;              // what each ring is smaller by
constexpr float kGlowTexels = 16.0f, kGlowCentreTexel = 15.5f;

struct GlowLayer {
  std::int32_t centreX, centreY;   // the chip's sixteenths, before the scroll
};
constexpr GlowLayer kGlowLayers[2] = {{0x7880, 0x83F0}, {0x9180, 0x7C20}};

// The phases of the two layers (immediates of `0x2496B0`): the first is drawn under `kFirstEnd`, comes in over the first `kFirstIn` phases and leaves after `kFirstOut`; the second is drawn after
// `kSecondStart`, comes in over `kSecondIn` phases and leaves after `kSecondOut`.
constexpr std::int32_t kFirstIn = 0x3C, kFirstOut = 0x357, kFirstEnd = 0x375, kSecondStart = 0x366, kSecondIn = 0x1E, kSecondOut = 0x6CC;

// The brightness (0 to 128) of layer `layer` at `phase`, or a negative number when the layer is not drawn.
float glowBrightness(int layer, std::int32_t phase) {
  if (layer == 0) {
    if (phase >= kFirstEnd) return -1.0f;
    if (phase < kFirstIn) return blendChannel(0.0f, kGlowFull, static_cast<float>(phase) * kPerSixty);
    if (phase > kFirstOut) return blendChannel(kGlowFull, 0.0f, static_cast<float>(phase - kFirstOut) * kPerThirty);
    return kGlowFull;
  }
  const std::int32_t since = phase - kSecondStart;
  if (since < 1) return -1.0f;
  if (since < kSecondIn) return blendChannel(0.0f, kGlowFull, static_cast<float>(since) * kPerThirty);
  if (phase > kSecondOut) return blendChannel(kGlowFull, 0.0f, static_cast<float>(phase - kSecondOut) * kPerSixty);
  return kGlowFull;
}

void addGlows(ScreenDraw& draw, const view::TitleFrame& frame, const TitleAtlas& atlas) {
  for (int layer = 0; layer < 2; ++layer) {
    const float brightness = glowBrightness(layer, frame.gridPhase);
    if (brightness < 0.0f) continue;
    const float level = brightness / kAlphaOne;
    const std::int32_t centreX = kGlowLayers[layer].centreX - frame.gridScroll / 2, centreY = kGlowLayers[layer].centreY;
    std::int32_t halfWidth = kGlowHalfWidth, halfHeight = kGlowHalfHeight;
    for (std::int32_t ring = 0; ring < kGlowRings; ++ring) {
      for (std::uint32_t corner = 0; corner < 4; ++corner) {
        const std::int32_t cornerX = (corner & 1) == 0 ? centreX - halfWidth : centreX + halfWidth;
        const std::int32_t cornerY = (corner & 2) == 0 ? centreY - halfHeight : centreY + halfHeight;
        ScreenQuad quad;
        if (!spriteQuad(quad, {screenX(centreX), screenY(centreY), kGlowCentreTexel, kGlowCentreTexel}, {screenX(cornerX), screenY(cornerY), 0.0f, 0.0f}, kGlowTexels, kGlowTexels, kGlowClipTop,
                        kGlowClipBottom)) {
          continue;
        }
        setColour(quad, level, level, level, kGlowAlpha);
        quad.image = atlas.glow[static_cast<std::size_t>(layer)];
        quad.blend = ScreenBlend::Add;
        draw.quads.push_back(quad);
      }
      halfWidth = static_cast<std::int32_t>(static_cast<float>(halfWidth) - kGlowWidthStep);
      halfHeight = static_cast<std::int32_t>(static_cast<float>(halfHeight) - kGlowHeightStep);
    }
  }
}

// The grid (`0x249D10(phase, scroll, 0x1C40)`): one quad over the picture between the bars, sliding with the whole scroll, that reads the grid's picture in perspective (ten times across, the far edge at
// the top) and multiplies what is under it by the picture's alpha: a cell brightens (0xB0), a line darkens (0x68).
constexpr std::int32_t kGridLeft = 0x4CC0, kGridRight = 0xB340, kGridTop = 0x7A70, kGridBottom = 0x85B0;
constexpr float kGridAcross = 5.0f;                      // S at the right edge, its negative at the left
constexpr float kGridFarT = 0.49f, kGridFarQ = 0.36f;    // the top edge's T and Q (the words at 0x333390 and 0x333394)
constexpr float kGridNearT = 4.99f, kGridNearQ = 0.6f;   // the bottom edge's (0x333398, 0x33339C)

void addGrid(ScreenDraw& draw, const view::TitleFrame& frame, const TitleAtlas& atlas) {
  ScreenQuad quad;
  const float xs[2] = {screenX(kGridLeft - frame.gridScroll), screenX(kGridRight - frame.gridScroll)}, ys[2] = {screenY(kGridTop), screenY(kGridBottom)};
  for (std::size_t i = 0; i < 4; ++i) {
    const bool near = (i >> 1) != 0;
    quad.corners[i] = {xs[i & 1], ys[i >> 1], (i & 1) != 0 ? kGridAcross : -kGridAcross, near ? kGridNearT : kGridFarT, near ? kGridNearQ : kGridFarQ, 0.0f, 0.0f, 0.0f, 255.0f / kAlphaOne};
  }
  quad.image = atlas.gridFirst + frame.gridShift % kTitleGridImages;
  quad.blend = ScreenBlend::Multiply;
  quad.wrap = ScreenWrap::Repeat;
  draw.quads.push_back(quad);
}

core::Status addSprites(ScreenDraw& draw, const view::TitleFrame& frame, const TitleAtlas& atlas) {
  for (const view::TitleSprite& sprite : frame.sprites) {
    const std::uint32_t block = static_cast<std::uint32_t>(sprite.source & 0x3FFF), paletteBlock = static_cast<std::uint32_t>((sprite.source >> 37) & 0x3FFF);
    const auto piece = std::find_if(atlas.pieces.begin(), atlas.pieces.end(), [&](const TitlePiece& p) { return p.block == block && p.paletteBlock == paletteBlock; });
    const std::string name = "sprite " + std::to_string(sprite.index);
    if (piece == atlas.pieces.end()) return core::failed(name + " names a picture at block " + std::to_string(block) + " with its palette at " + std::to_string(paletteBlock) + ", which the title's pictures do not hold");
    const float left = static_cast<float>(piece->x), top = static_cast<float>(piece->y), width = static_cast<float>(piece->width), height = static_cast<float>(piece->height);
    if (std::min(sprite.u0, sprite.u1) < left || std::max(sprite.u0, sprite.u1) > left + width + 1.0f || std::min(sprite.v0, sprite.v1) < top || std::max(sprite.v0, sprite.v1) > top + height + 1.0f) {
      return core::failed(name + " reads texels outside its picture");
    }
    ScreenQuad quad;
    if (!spriteQuad(quad, {sprite.x0, sprite.y0, sprite.u0 - left, sprite.v0 - top}, {sprite.x1, sprite.y1, sprite.u1 - left, sprite.v1 - top}, width, height, 0.0f, kScreenHeight)) continue;
    setColour(quad, 1.0f, 1.0f, 1.0f, static_cast<float>(sprite.alpha) / kAlphaOne);
    quad.image = static_cast<std::uint32_t>(piece - atlas.pieces.begin());
    draw.quads.push_back(quad);
  }
  return core::done();
}

// A black rectangle over the whole screen, laid over by `alpha` (the game's byte).
void addShade(ScreenDraw& draw, std::uint8_t alpha) {
  if (alpha != 0) draw.quads.push_back(screenFill(0.0f, 0.0f, kScreenWidth, kScreenHeight, 0.0f, 0.0f, 0.0f, static_cast<float>(alpha) / kAlphaOne));
}

}  // namespace

std::vector<std::uint8_t> titleGridAlpha(std::uint32_t shift) {
  std::vector<std::uint8_t> alpha(std::size_t{kTitleGridSize} * kTitleGridSize);
  for (std::uint32_t y = 0; y < kTitleGridSize; ++y) {
    for (std::uint32_t x = 0; x < kTitleGridSize; ++x) {
      // The sprite reads the small target from (shift / 16, 0.5) to 16 texels further over its 64 pixels: a quarter of a texel a pixel, in sixteenths of a texel, and the chip's bilinear read blends
      // the four texels about the place half a texel back, by sixteenths.
      const std::int32_t u = static_cast<std::int32_t>(shift) + 4 * static_cast<std::int32_t>(x) - 8, v = 4 * static_cast<std::int32_t>(y);
      const std::int32_t column = u >> 4, row = v >> 4;
      const std::uint32_t fu = static_cast<std::uint32_t>(u) & 15, fv = static_cast<std::uint32_t>(v) & 15;
      const std::uint32_t blended = gridCell(column, row) * (16 - fu) * (16 - fv) + gridCell(column + 1, row) * fu * (16 - fv) + gridCell(column, row + 1) * (16 - fu) * fv + gridCell(column + 1, row + 1) * fu * fv;
      alpha[std::size_t{y} * kTitleGridSize + x] = static_cast<std::uint8_t>(blended >> 8);
    }
  }
  return alpha;
}

core::Outcome<TitleAtlas> titleAtlas(std::span<const assets::RunPicture> pictures) {
  using AtlasResult = core::Outcome<TitleAtlas>;
  // The glows' texture words are immediates of `0x2496B0`: the buffer at block 0x1C00, the second layer's picture 16 pixels to the right in it (its word names block 0x1C04, the same buffer's next column).
  constexpr std::uint32_t kGlowBlock = 0x1C00, kGlowSize = 16;
  TitleAtlas atlas;
  bool found[2] = {false, false};
  for (std::size_t i = 0; i < pictures.size(); ++i) {
    const assets::RunPicture& picture = pictures[i];
    atlas.pieces.push_back({picture.block, picture.paletteBlock, picture.x, picture.y, picture.texture.width, picture.texture.height});
    if (picture.texture.indexed || picture.block != kGlowBlock || picture.y != 0 || picture.texture.width != kGlowSize || picture.texture.height != kGlowSize) continue;
    if (picture.x != 0 && picture.x != kGlowSize) continue;
    const std::size_t layer = picture.x / kGlowSize;
    atlas.glow[layer] = static_cast<std::uint32_t>(i);
    found[layer] = true;
  }
  if (!found[0] || !found[1]) return AtlasResult::failure("the title's pictures do not hold the two 16 x 16 colour pictures of the glows");
  return AtlasResult::success(std::move(atlas));
}

core::Outcome<ScreenDraw> buildTitleDraw(const view::TitleFrame& frame, const TitleAtlas& atlas) {
  ScreenDraw draw;
  if (!frame.drawn) return Result::success(std::move(draw));   // the build: nothing is drawn, the picture is black
  if (frame.sceneDrawn) {
    addBars(draw);
    addGlows(draw, frame, atlas);
    addGrid(draw, frame, atlas);
    if (const core::Status status = addSprites(draw, frame, atlas); !status.ok()) return Result::failure("the title's draw: " + status.error);
  }
  addShade(draw, frame.clearAlpha);                   // the colour fill the title comes in from (`0x21E968`), in a later list than the scene's
  if (frame.fading) addShade(draw, frame.fadeAlpha);   // the leaving fade (`0x259E30`)
  if (!withinCapacity(draw)) return Result::failure("the title's draw holds " + std::to_string(draw.quads.size()) + " primitives, over the capacity");
  return Result::success(std::move(draw));
}

}  // namespace kamata::render
