// The title's draw list (src/render/frontend/title_build.h, screen_draw.h) on the CPU, over made-up pictures (no byte of the game is in it): what protects the reading of the game's draw calls.
// The grid's picture is the small target magnified with the chip's bilinear read; the atlas finds the glows' pictures by their place; a tick before the scene is one black rectangle; the scene is the
// bars, the glows (cut to the rows the chip's scissor leaves, their brightness by the phase), the grid's quad (the picture by the shift, read in perspective, multiplying) and the sprites (found by their
// texture word, one texel a pixel), then the fill and the leaving fade; the hash follows every field; a sprite the pictures do not hold is refused.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <span>
#include <vector>

#include "check.h"
#include "render/frontend/screen_draw.h"
#include "render/frontend/title_build.h"
#include "render/frontend/title_pictures.h"

using namespace kamata;
using namespace kamata::render;

namespace {

assets::RunPicture picture(std::uint32_t block, std::uint32_t paletteBlock, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, bool indexed) {
  assets::RunPicture p;
  p.block = block, p.paletteBlock = paletteBlock, p.x = x, p.y = y;
  p.texture.width = width, p.texture.height = height, p.texture.indexed = indexed;
  const std::size_t texels = std::size_t{width} * height;
  if (indexed) p.texture.indices.assign(texels, 1), p.texture.palette[1] = 0x80402010u;
  else p.texture.colours.assign(texels, 0x80402010u);
  return p;
}

// The pictures of a run like the game's: a sheet's strip, a logo, and the two colour pictures of the glows.
std::vector<assets::RunPicture> pictures() {
  return {picture(0x1A40, 0x2001, 0, 16, 152, 19, true), picture(0x1B00, 0x2020, 0, 0, 448, 49, true), picture(0x1C00, 0, 0, 0, 16, 16, false), picture(0x1C00, 0, 16, 0, 16, 16, false)};
}

std::uint64_t textureWord(std::uint32_t block, std::uint32_t paletteBlock) { return std::uint64_t{block} | (std::uint64_t{paletteBlock} << 37); }

view::TitleFrame sceneFrame(std::uint16_t phase) {
  view::TitleFrame frame;
  frame.phase = view::TitlePhase::Running;
  frame.drawn = frame.sceneDrawn = true;
  frame.gridPhase = phase;
  frame.gridScroll = 0x3200 - (phase * 0x2580) / 900;
  frame.gridShift = static_cast<std::uint8_t>(~((phase * 0xC0) / 0x1E) & 0xFF);
  return frame;
}

bool near(float a, float b, float tolerance = 1e-4f) { return std::fabs(a - b) <= tolerance; }

std::size_t count(const ScreenDraw& draw, ScreenBlend blend) {
  std::size_t n = 0;
  for (const ScreenQuad& quad : draw.quads) n += quad.blend == blend ? 1 : 0;
  return n;
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runTitleBuildUnit() {
  // The grid's picture. With no shift, the picture's pixel x reads the small target at x / 4 - 0.5 texels: pixel 2 is the middle of texel 0 (a line: 0x68), pixel 10 the middle of texel 2 (a cell
  // between lines across; down, row 10 is a cell too: 0xB0), and pixel 4 lies halfway between texels 0 and 1 (line and cell: their mean on a cell row). Down, the picture's row y reads the target at
  // y / 4 texels: row 0 is the middle of texel row 0 (a line) and row 2 halfway to the next.
  const std::vector<std::uint8_t> grid = titleGridAlpha(0);
  CHECK(grid.size() == std::size_t{kTitleGridSize} * kTitleGridSize);
  const auto at = [&grid](std::uint32_t x, std::uint32_t y) { return grid[std::size_t{y} * kTitleGridSize + x]; };
  CHECK(at(2, 10) == 0x68 && at(10, 10) == 0xB0 && at(10, 0) == 0x68 && at(10, 2) == (0x68 + 0xB0) / 2 && at(4, 10) == (0x68 + 0xB0) / 2);
  CHECK(at(2, 2) == 0x68 && at(18, 10) == 0x68 && at(26, 10) == 0xB0);
  // A shift of 16 sixteenths is one texel: the picture moves four pixels; 64 sixteenths is the grid's period.
  const std::vector<std::uint8_t> moved = titleGridAlpha(16);
  CHECK(moved[10 * kTitleGridSize + 14] == 0x68 && moved[10 * kTitleGridSize + 6] == 0xB0);
  CHECK(titleGridAlpha(64) == grid && titleGridAlpha(7) != grid);

  const std::vector<assets::RunPicture> run = pictures();
  const auto atlas = titleAtlas(run);
  CHECK(atlas.ok());
  if (!atlas.ok()) return 1;
  CHECK(atlas.value.pieces.size() == 4 && atlas.value.glow[0] == 2 && atlas.value.glow[1] == 3);
  std::vector<assets::RunPicture> oneGlow = run;
  oneGlow.pop_back();
  CHECK(!titleAtlas(oneGlow).ok());

  // The pictures as the pass is given them: the run's, in order, as RGBA8, then the grid's 64, one for each shift, and the atlas says where the grid's begin.
  assets::PictureRun art;
  art.pictures = run;
  const auto made = TitlePictures::make(art);
  CHECK(made.ok());
  if (!made.ok()) return 1;
  const std::span<const PictureView> images = made.value->images();
  CHECK(images.size() == run.size() + kTitleGridImages);
  for (std::size_t i = 0; i < run.size() && i < images.size(); ++i) CHECK(images[i].width == run[i].texture.width && images[i].height == run[i].texture.height && images[i].rgba.size() == std::size_t{images[i].width} * images[i].height * 4);
  for (const std::uint32_t shift : {0u, 7u, 63u}) {
    const PictureView& image = images[run.size() + shift];
    const std::vector<std::uint8_t> alpha = titleGridAlpha(shift);
    bool same = image.width == kTitleGridSize && image.height == kTitleGridSize && image.rgba.size() == alpha.size() * 4;
    for (std::size_t i = 0; same && i < alpha.size(); ++i) same = image.rgba[i * 4] == 255 && image.rgba[i * 4 + 3] == alpha[i];
    CHECK(same);
  }
  // The grid's quad of a tick names the picture of its shift in that list.
  view::TitleFrame shifted = sceneFrame(600);
  shifted.gridShift = 7;
  const auto shiftedDraw = made.value->draw(shifted);
  CHECK(shiftedDraw.ok());
  if (shiftedDraw.ok()) {
    bool found = false;
    for (const ScreenQuad& quad : shiftedDraw.value.quads) found = found || (quad.blend == ScreenBlend::Multiply && quad.image == run.size() + 7);
    CHECK(found);
  }
  assets::PictureRun noGlows;
  noGlows.pictures = oneGlow;
  CHECK(!TitlePictures::make(noGlows).ok());

  // The build draws nothing; a tick before the scene is the black fill alone.
  view::TitleFrame loading;
  const auto nothing = buildTitleDraw(loading, atlas.value);
  CHECK(nothing.ok() && nothing.value.quads.empty());
  view::TitleFrame before;
  before.drawn = true, before.clearAlpha = 0x80;
  const auto black = buildTitleDraw(before, atlas.value);
  CHECK(black.ok() && black.value.quads.size() == 1);
  if (black.ok() && black.value.quads.size() == 1) {
    const ScreenQuad& fill = black.value.quads[0];
    CHECK(fill.image == kNoScreenImage && fill.blend == ScreenBlend::Over && near(fill.corners[3].x, 640.0f) && near(fill.corners[3].y, 448.0f) && near(fill.corners[0].alpha, 1.0f) && near(fill.corners[0].red, 0.0f));
  }

  // The scene at phase 600: the first glow alone (whole), no sprite. Four bar quads, 16 glow sprites less the ones the scissor removes, one grid quad.
  const view::TitleFrame blue = sceneFrame(600);
  const auto scene = made.value->draw(blue);   // through the pictures, as the program does: they place the grid's images after the run's
  CHECK(scene.ok());
  if (scene.ok()) {
    const ScreenDraw& draw = scene.value;
    CHECK(count(draw, ScreenBlend::Multiply) == 1 && count(draw, ScreenBlend::Over) == 4);
    // The bars come first: the top one whole to row 46, then falling to nothing at 58.
    CHECK(near(draw.quads[0].corners[3].y, 46.0f) && near(draw.quads[0].corners[2].alpha, 1.0f));
    CHECK(near(draw.quads[1].corners[0].y, 46.0f) && near(draw.quads[1].corners[2].y, 58.0f) && near(draw.quads[1].corners[0].alpha, 1.0f) && near(draw.quads[1].corners[2].alpha, 0.0f));
    CHECK(near(draw.quads[3].corners[0].y, 394.0f) && near(draw.quads[3].corners[0].alpha, 0.0f) && near(draw.quads[3].corners[2].alpha, 1.0f));
    // The glows: every one reads the first layer's picture, is added by 0x30 and lies inside the scissor's rows.
    std::size_t glows = 0;
    for (const ScreenQuad& quad : draw.quads) {
      if (quad.blend != ScreenBlend::Add) continue;
      ++glows;
      CHECK(quad.image == 2 && near(quad.corners[0].alpha, 48.0f / 128.0f) && near(quad.corners[0].red, 1.0f));
      CHECK(quad.corners[0].y >= 46.0f && quad.corners[3].y <= 410.0f && quad.corners[3].y > quad.corners[0].y);
    }
    // The first layer's centre is at row 350 and its rings reach 180, 144, 108 and 72 lines up and down: the lower half of every ring is cut at row 410 (60 rows are left), the upper halves are whole
    // but the outermost, which begins above row 46.
    CHECK(glows == 16);
    // The grid: the picture of the frame's shift, repeated, multiplying, read in perspective (the far edge at the top).
    const ScreenQuad* gridQuad = nullptr;
    for (const ScreenQuad& quad : draw.quads) {
      if (quad.blend == ScreenBlend::Multiply) gridQuad = &quad;
    }
    CHECK(gridQuad != nullptr);
    if (gridQuad != nullptr) {
      CHECK(gridQuad->image == 4 + blue.gridShift % kTitleGridImages && gridQuad->wrap == ScreenWrap::Repeat && gridQuad->filter == ScreenFilter::Linear);
      CHECK(near(gridQuad->corners[0].y, 46.0f) && near(gridQuad->corners[2].y, 406.0f));
      CHECK(near(gridQuad->corners[0].s, -5.0f) && near(gridQuad->corners[1].s, 5.0f) && near(gridQuad->corners[0].q, 0.36f) && near(gridQuad->corners[2].q, 0.6f) && near(gridQuad->corners[2].t, 4.99f));
      // The quad slides with the whole scroll: its left edge is 0x4CC0 - scroll - 0x6C00 sixteenths of a pixel.
      CHECK(near(gridQuad->corners[0].x, static_cast<float>(0x4CC0 - blue.gridScroll - 0x6C00) / 16.0f));
      CHECK(near(gridQuad->corners[0].alpha, 255.0f / 128.0f));
    }
  }

  // The glows' brightness: the first layer comes in over 60 phases (phase 30: half, cut to a whole number of the chip's bytes) and is gone at 885; the second begins after 870.
  const auto level = [&atlas](std::uint16_t phase, std::uint32_t image) {
    const auto draw = buildTitleDraw(sceneFrame(phase), atlas.value);
    for (const ScreenQuad& quad : draw.value.quads) {
      if (quad.blend == ScreenBlend::Add && quad.image == image) return quad.corners[0].red;
    }
    return -1.0f;
  };
  CHECK(near(level(30, 2), 64.0f / 128.0f) && near(level(0, 2), 0.0f) && near(level(100, 2), 1.0f) && near(level(870, 2), 64.0f / 128.0f) && level(885, 2) < 0.0f);
  CHECK(level(870, 3) < 0.0f && near(level(885, 3), 64.0f / 128.0f) && near(level(1000, 3), 1.0f) && near(level(1770, 3), 64.0f / 128.0f));

  // A sprite: found by its texture word, its texels counted from its picture's corner and moved half a pixel, so that a sprite of one texel a pixel reads whole texels.
  view::TitleFrame withSprite = sceneFrame(600);
  view::TitleSprite sprite;
  sprite.index = 1, sprite.alpha = 0x40;
  sprite.source = textureWord(0x1A40, 0x2001);
  sprite.u0 = 0.5f, sprite.v0 = 16.5f, sprite.u1 = 152.5f, sprite.v1 = 35.5f;
  sprite.x0 = 246.0f, sprite.y0 = 326.0f, sprite.x1 = 398.0f, sprite.y1 = 345.0f;
  withSprite.sprites.push_back(sprite);
  withSprite.clearAlpha = 0x20;
  withSprite.fading = true, withSprite.fadeAlpha = 0x10;
  const auto sprites = buildTitleDraw(withSprite, atlas.value);
  CHECK(sprites.ok());
  if (sprites.ok()) {
    const std::vector<ScreenQuad>& quads = sprites.value.quads;
    const ScreenQuad& text = quads[quads.size() - 3];   // then the fill and the fade
    CHECK(text.image == 0 && text.blend == ScreenBlend::Over && near(text.corners[0].alpha, 0.5f) && near(text.corners[0].red, 1.0f));
    CHECK(near(text.corners[0].x, 246.0f) && near(text.corners[3].x, 398.0f) && near(text.corners[0].y, 326.0f) && near(text.corners[3].y, 345.0f));
    CHECK(near(text.corners[0].s, 0.0f) && near(text.corners[3].s, 1.0f) && near(text.corners[0].t, 0.0f) && near(text.corners[3].t, 1.0f));
    CHECK(near(quads[quads.size() - 2].corners[0].alpha, 0.25f) && near(quads.back().corners[0].alpha, 0.125f) && quads.back().image == kNoScreenImage);
    // The hash follows the list: another alpha, another hash; the same frame, the same hash.
    view::TitleFrame other = withSprite;
    other.sprites[0].alpha = 0x41;
    CHECK(hashScreenDraw(sprites.value) == hashScreenDraw(buildTitleDraw(withSprite, atlas.value).value));
    CHECK(hashScreenDraw(sprites.value) != hashScreenDraw(buildTitleDraw(other, atlas.value).value));
  }

  // A sprite whose word names no picture, and one that reads outside its picture, are refused.
  view::TitleFrame stray = withSprite;
  stray.sprites[0].source = textureWord(0x1A40, 0x2004);
  CHECK(!buildTitleDraw(stray, atlas.value).ok());
  view::TitleFrame outside = withSprite;
  outside.sprites[0].u1 = 300.0f;
  CHECK(!buildTitleDraw(outside, atlas.value).ok());

  if (g_failures == 0) std::printf("title_build_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
