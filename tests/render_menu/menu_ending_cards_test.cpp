// The ending's title cards, ticker, glow and beams over made-up data (src/render/menu/menu_ending_cards.h, docs/status/k8/ending.md 5b): the fade, the letters' lerp and echo, the glow's scissor and tile, the first
// card's blinking logo and opening scales, the crew line's pieces, the ticker's wrap, and the beams' three phases. No byte of the game is in it; the match against the oracle's frames is ending.md 5b.
#include <cmath>
#include <cstdio>

#include "render/menu/menu_ending_cards.h"
#include "view/ending_helpers.h"

using namespace kamata::render::menu;
using kamata::render::Blend2d;
using kamata::render::TextureId;

namespace {

int g_failures = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                               \
    }                                                             \
  } while (0)

bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

constexpr std::uint64_t texture(std::uint32_t block, std::uint32_t palette) { return block | static_cast<std::uint64_t>(palette) << 37; }

// An art with a 128 by 64 picture (block 100, palette 200), the strip texture the crew line and the first card use and the ticker's.
MenuEndingCardsArt made() {
  MenuEndingCardsArt art;
  art.enabled = true;
  art.recordBase = 0x1000;
  art.glow = TextureId{9};
  art.textures.push_back({100, 200, 0, 0, 128, 64, TextureId{1}});
  art.textures.push_back({6912, 7072, 0, 0, 536, 16, TextureId{2}});    // the crew line
  art.textures.push_back({6912, 7073, 0, 16, 512, 17, TextureId{3}});   // the ticker
  art.textures.push_back({6912, 7074, 0, 33, 284, 17, TextureId{4}});   // the first card's text
  art.textures.push_back({6912, 7075, 0, 50, 52, 46, TextureId{5}});    // its logo
  // A card whose picture is 128 by 64 texels (the corners 0.5 and 128.5, 64.5), centred, 400 by 400 half sizes (sixteenths) shrinking by 100 and moving 160 to the right over its length.
  art.records[3] = {texture(100, 200), 0x00080008, 0x04080808, {0, 0, 6400, 6400}, {160, 0, -100, 0}};
  art.strips[0] = {texture(6912, 7075), 0x03280008, 0x06080338, 0x330, 0x170, 0, 0};
  art.strips[1] = {texture(6912, 7074), 0x02180008, 0x031811B8, 0x11B0, 0x80, 0x8D0, 0x40};
  art.crewTexture = texture(6912, 7072);
  art.tickerTexture = texture(6912, 7073);
  art.crew[0] = {0x00080008, 0x00C80378, 0x350, 0x760, 0x2D0, -0xF0, 0x370, 0x60};
  art.crew[1] = {0x00080388, 0x00F81B68, 0x470, 0x818, 0x2C0, -0xE0, 0x17E0, 0x78};
  art.crew[2] = {0x00081B78, 0x00D82168, 0x18E0, 0x8F8, 0x400, -0xD0, 0x5F0, 0x68};
  return art;
}

}  // namespace

int main() {
  const MenuEndingCardsArt art = made();

  // The fade: black over the whole screen at alpha / 128; nothing for 0.
  CHECK(!endingFade(0) && !endingFade(-4));
  const auto fade = endingFade(64);
  CHECK(fade && fade->blend == Blend2d::Alpha && near(fade->colour.alpha, 0.5f) && near(fade->width, 640.0f) && near(fade->height, 448.0f) && near(fade->colour.red, 0.0f));
  CHECK(near(endingFade(200)->colour.alpha, 1.0f));

  // The letters: the record at 0x1000 + 3 * 0x28, two sprites (the second a tenth smaller), added with 0x2A of 0x80, clipped to the layer rows 44 to 404; tick 0 of 600 puts the first at the centre (320, 224)
  // 800 pixels wide and 800 layer rows high, cut to the scissor.
  const auto letters = endingLetters(art, 0, 600, 0x1000 + 3 * 0x28);
  CHECK(letters.size() == 2);
  if (letters.size() == 2) {
    CHECK(near(letters[0].x, 320.0f - 400.0f) && near(letters[0].width, 800.0f) && near(letters[0].y, 44.0f) && near(letters[0].height, 360.0f));
    CHECK(near(letters[0].colour.red, 42.0f / 128.0f) && letters[0].blend == Blend2d::Additive && letters[0].texture == TextureId{1});
    CHECK(near(letters[1].width, 720.0f));   // 6400 - 640 = 5760 sixteenths a side: 720 pixels
    // The texture rows follow the cut: the rows 44 to 404 of 448 map to the middle of the picture's 64 rows (0.5 to 64.5 of 64).
    CHECK(letters[0].v0 > 0.5f / 64.0f && letters[0].v1 < 64.5f / 64.0f);
  }
  const auto later = endingLetters(art, 300, 600, 0x1000 + 3 * 0x28);   // half way: the centre 80 sixteenths right (5 pixels), the half width 6350 sixteenths (396.875 pixels)
  CHECK(later.size() == 2 && near(later[0].x, 320.0f + 5.0f - 396.875f) && near(later[0].width, 793.75f));
  std::size_t unknown = 0;
  CHECK(endingLetters(art, 0, 600, 0x1001, &unknown).empty() && endingLetters(art, 0, 600, 0x0F00, &unknown).empty() && unknown == 2);   // not a record's address: counted
  MenuEndingCardsArt bare;
  CHECK(endingLetters(bare, 0, 600, 0x1000).empty());

  // The glow: one Scale quad over the screen's rows 44 to 404, its texture the grid tile laid 16 by 12 times (249.56 of 256 texels across, 189.44 of 192 down the whole screen).
  const auto glow = endingGlow(art);
  CHECK(glow.size() == 1 && glow[0].blend == Blend2d::Scale && glow[0].texture == TextureId{9} && near(glow[0].y, 44.0f) && near(glow[0].height, 360.0f) && near(glow[0].width, 640.0f));
  CHECK(!glow.empty() && near(glow[0].u1, 249.5625f / 256.0f) && near(glow[0].v0, 189.4375f / 192.0f * 44.0f / 448.0f) && near(glow[0].v1, 189.4375f / 192.0f * 404.0f / 448.0f));
  CHECK(endingGlow(bare).empty());

  // The first card: the logo blinks (tick 0x10 and before: not drawn; the alpha rises to 0x80 at 0x2C, back to 0 at 0x48), the line of text grows from its pivot. The line's rows are 216 to 232 (the pivot 4 field
  // rows, 8 layer rows, above the centre 224).
  CHECK(endingFirstCard(art, 0x10).size() == 1);   // the line only
  const auto early = endingFirstCard(art, 0x2C);
  CHECK(early.size() == 2 && near(early[0].colour.alpha, 1.0f) && near(early[0].x, 144.0f) && near(early[0].width, 51.0f) && near(early[0].y, 200.0f) && near(early[0].height, 46.0f));
  CHECK(endingFirstCard(art, 0x48).size() == 2 && near(endingFirstCard(art, 0x48)[0].colour.alpha, 0.0f));
  // The text line at full scale from tick 0x10: the pivot (141, 4) at (330, 224), 283 pixels wide.
  const auto settled = endingFirstCard(art, 0x100);
  CHECK(settled.size() == 2 && near(settled[1].x, 330.0f - 141.0f) && near(settled[1].width, 283.0f) && near(settled[1].y, 224.0f - 8.0f)&& near(settled[1].height, 16.0f) && near(settled[1].colour.alpha, 1.0f));
  // Tick 0: the scales 5 and 0.01, the alpha 0: far wider, nearly flat.
  const auto opening = endingFirstCard(art, 0);
  CHECK(opening.size() == 1 && near(opening[0].colour.alpha, 0.0f) && opening[0].width > 1000.0f && opening[0].height < 1.0f);
  CHECK(endingFirstCard(bare, 0x100).empty());

  // The crew line: the three pieces and the line under them; the line grows, rises and its grey goes from 0x40 to 0x80 (0.25 to 0.5 of 1).
  const auto crew0 = endingSecondCard(art, 0), crew1 = endingSecondCard(art, 0x168);
  CHECK(crew0.size() == 4 && crew1.size() == 4);
  if (crew0.size() == 4 && crew1.size() == 4) {
    CHECK(near(crew0[3].colour.red, 64.0f / 255.0f) && near(crew1[3].colour.red, 128.0f / 255.0f) && near(crew0[3].width, 2.0f * 0.0f) && crew1[3].width > crew0[3].width);
    CHECK(near(crew0[0].width, 33.0f) && crew1[0].x > crew0[0].x);   // the first piece is 55 pixels wide, grown from 0.6 of it
  }

  // The beams: closing (Scale, two draws a line, eight lines, the ones off the screen dropped), one white line at x = 58, then spreading grey lines that fade.
  const auto closing = endingBeams(0);
  CHECK(!closing.empty() && closing[0].blend == Blend2d::Scale && closing.size() % 2 == 0);
  const auto centre = endingBeams(0x100);
  CHECK(centre.size() == 1 && centre[0].blend == Blend2d::Additive && near(centre[0].x, 58.0f) && near(centre[0].width, 1.0f) && near(centre[0].y, 44.0f) && near(centre[0].height, 360.0f) && near(centre[0].colour.red, 1.0f));
  const auto spread = endingBeams(0x2DD3 + 20);
  CHECK(spread.size() >= 6 && spread[0].blend == Blend2d::Additive && spread[0].colour.red < 0.5f && spread[0].colour.red > 0.3f);
  CHECK(endingBeams(0x2DD3 + 40)[0].colour.red < spread[0].colour.red);

  // The ticker: fades in over 0x78 ticks; from tick 0 the strip is at x 100 to 540, rows 216 to 232; where it crosses the texture's 512 texels it is two pieces.
  const auto ticker0 = endingTicker(art, 0), ticker1 = endingTicker(art, 0x100);
  CHECK(ticker0.size() == 1 && near(ticker0[0].colour.alpha, 0.0f) && near(ticker0[0].x, 100.0f) && near(ticker0[0].width, 440.0f) && near(ticker0[0].y, 216.0f) && near(ticker0[0].height, 16.0f));
  CHECK(ticker1.size() == 2 && near(ticker1[0].colour.alpha, 1.0f));   // 0x100 ticks in: 2,890 sixteenths of the texture's 8,192 plus the 7,700 span: past the edge
  bool wrapped = false;
  for (std::uint32_t t = 0; t < 400 && !wrapped; ++t) wrapped = endingTicker(art, t).size() == 2;
  CHECK(wrapped);

  CHECK(kamata::view::ending_helpers::isParentHelper(0x247100) && kamata::view::ending_helpers::isParentHelper(0x246FF0) && !kamata::view::ending_helpers::isParentHelper(kamata::view::ending_helpers::kEndingGlowHelper));

  if (g_failures != 0) return 1;
  std::printf("render menu ending cards: all checks passed\n");
  return 0;
}
