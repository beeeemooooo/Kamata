// The renderer's reading of the logo screen's facts (src/render/frontend/logo_build.h, logo_draw.h): the draw list of each phase, the sprite routine's rectangle, the streaks' triangles, the atlas's
// images and the value-by-value hash. What each check protects is stated at it.
#include <cstdint>
#include <cstdio>
#include <utility>
#include <vector>

#include "check.h"
#include "render/frontend/logo_build.h"

using namespace kamata::render;
namespace view = kamata::view;
namespace assets = kamata::assets;

namespace {

LogoAtlasImages identity() {
  LogoAtlasImages images{};
  for (std::size_t i = 0; i < images.size(); ++i) images[i] = static_cast<std::uint32_t>(i + 3);   // the atlas pieces are the file's images 3 to 13
  return images;
}

view::LogoFrame settled() {
  view::LogoFrame frame;
  frame.phase = view::LogoPhase::Settled;
  frame.dotFog = 200;
  frame.dots.push_back({100.0f, 201.0f, 77});
  frame.dots.push_back({210.5f, 230.0f, 3});
  frame.produced = true;
  frame.producedSprite = {view::kLogoProducedPiece, 240, 192, 0x80808080u, 0};
  return frame;
}

void settledPhase() {
  const auto built = buildLogoDraw(settled(), identity());
  CHECK(built.ok());
  const LogoDraw& draw = built.value;
  // The dots are in the field: x as it is, y of the 448-row screen halved (a field line is two rows); the fog is the frame's, the alpha one.
  CHECK(draw.points.size() == 2 && draw.points[0].x == 100.0f && draw.points[0].y == 100.5f && draw.points[0].colour.red == 77 && draw.points[0].colour.green == 0 && draw.points[0].fog == 200 &&
        draw.points[0].colour.alpha == kLogoAlphaOne);
  CHECK(draw.points[1].x == 210.5f && draw.points[1].y == 115.0f);
  // "PRODUCED BY" (piece 10, 160 x 16 texels, mode 0): at x, the line y / 2 - 2, as wide as its texels and half as tall (mode bit 0 clear), laid over (bit 1 clear), the colour's bytes red first.
  CHECK(draw.sprites.size() == 1 && draw.sprites[0].image == 13 && draw.sprites[0].x0 == 240.0f && draw.sprites[0].y0 == 94.0f && draw.sprites[0].x1 == 400.0f && draw.sprites[0].y1 == 102.0f && !draw.sprites[0].additive);
  CHECK(draw.sprites[0].colour.red == 0x80 && draw.sprites[0].colour.alpha == 0x80);
  CHECK(draw.triangles.empty() && draw.shade == 0.0f && draw.feedbackAlpha == 0);
}

void buildUpPhase() {
  view::LogoFrame frame;
  frame.phase = view::LogoPhase::BuildUp;
  frame.streakAlpha = {2, 0, 1, 0, 0, 0};
  frame.streaks.push_back({100.0f, 202.0f, 140.0f, 210.0f, 150, 0});
  frame.streaks.push_back({101.0f, 202.0f, 141.0f, 210.0f, 150, 1});   // a group whose alpha is 0 draws nothing
  frame.streaks.push_back({102.0f, 204.0f, 100.0f, 204.0f, 99, 2});
  frame.cover = 64;
  frame.glow = true;
  frame.glowAlpha = 20;
  frame.parts[1].model = true;
  frame.parts[1].rotationX = 0.5f;
  frame.parts[1].translationY = -1.0f;
  frame.parts[1].translationZ = 2.0f;
  frame.parts[3].spriteCount = 3;
  frame.parts[3].sprites[0] = {3, 197, 201, 0x80808080u, 3};   // a sharp piece: full height, added
  frame.parts[3].sprites[1] = {3, 196, 201, 0x80808080u, 3};
  frame.parts[3].sprites[2] = {8, 197, 201, 0x80808080u, 1};   // a blurred one: full height, laid over
  const auto built = buildLogoDraw(frame, identity());
  CHECK(built.ok());
  const LogoDraw& draw = built.value;
  // Three triangles a streak: the apex (x1, y1 / 2) and a bar on x2 about y2 / 2 whose ends are the bars' sixteenths of a line; the colour is the dot's red with its group's alpha.
  CHECK(draw.triangles.size() == 6);
  CHECK(draw.triangles[0].x0 == 100.0f && draw.triangles[0].y0 == 101.0f && draw.triangles[0].x1 == 140.0f && draw.triangles[0].x2 == 140.0f);
  CHECK(draw.triangles[0].y1 == 105.0f - 24.0f / 16.0f && draw.triangles[0].y2 == 105.0f + 8.0f / 16.0f);
  CHECK(draw.triangles[2].y1 == 105.0f - 16.0f / 16.0f && draw.triangles[2].y2 == 105.0f + 16.0f / 16.0f);
  CHECK(draw.triangles[0].colour.red == 150 && draw.triangles[0].colour.alpha == 2 && draw.triangles[3].colour.red == 99 && draw.triangles[3].colour.alpha == 1);
  CHECK(draw.parts[1].draw && draw.parts[1].rotationX == 0.5f && draw.parts[1].translationY == -1.0f && draw.parts[1].translationZ == 2.0f && !draw.parts[0].draw);
  CHECK(draw.shade == 0.5f && draw.feedbackAlpha == 20);
  CHECK(draw.sprites.size() == 3 && draw.sprites[0].additive && draw.sprites[0].y1 - draw.sprites[0].y0 == 32.0f && !draw.sprites[2].additive && draw.sprites[2].image == 11);
  CHECK(draw.sprites[0].y0 == 98.5f);   // the line (201 - 4) / 2
}

void otherPhasesAndRefusals() {
  view::LogoFrame waiting;
  const auto empty = buildLogoDraw(waiting, identity());
  CHECK(empty.ok() && empty.value.points.empty() && empty.value.sprites.empty() && empty.value.triangles.empty() && empty.value.shade == 0.0f);
  view::LogoFrame bad = settled();
  bad.producedSprite.piece = 11;   // the atlas has eleven pieces, 0 to 10
  CHECK(!buildLogoDraw(bad, identity()).ok());
  view::LogoFrame many = settled();
  many.dots.assign(kMaxLogoPoints + 1, view::LogoDotPoint{});
  CHECK(!buildLogoDraw(many, identity()).ok());   // a tick over what a draw holds is refused, never cut
  view::LogoFrame badGroup;
  badGroup.phase = view::LogoPhase::BuildUp;
  badGroup.streaks.push_back({1.0f, 2.0f, 3.0f, 4.0f, 5, 6});   // the frame has alphas for groups 0 to 5
  CHECK(!buildLogoDraw(badGroup, identity()).ok());
  view::LogoFrame badParts;
  badParts.phase = view::LogoPhase::BuildUp;
  badParts.parts[2].spriteCount = view::kLogoPartSprites + 1;
  CHECK(!buildLogoDraw(badParts, identity()).ok());
  view::LogoFrame ending;
  ending.phase = view::LogoPhase::Ending;
  ending.dots.push_back({1.0f, 2.0f, 3});
  CHECK(buildLogoDraw(ending, identity()).value.points.empty());
}

assets::LogoImage piece(std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h, std::uint32_t chain = 3) {
  assets::LogoImage image;
  image.chain = chain;
  image.x = x, image.y = y;
  image.texture.width = w, image.texture.height = h;
  return image;
}

void atlasImages() {
  // The images of the file in order (chains 0 to 2, then the atlas's pieces in some order of their own): each atlas piece finds its image by its place, and a picture of another chain at the same place is not it.
  std::vector<assets::LogoImage> images;
  images.push_back(piece(0, 0, 8, 8, 0));
  images.push_back(piece(0, 0, 256, 256, 1));
  images.push_back(piece(128, 32, 64, 32, 2));
  for (std::size_t p = kLogoAtlasPieceCount; p-- > 0;) images.push_back(piece(kLogoAtlasPieces[p].x, kLogoAtlasPieces[p].y, kLogoAtlasPieces[p].width, kLogoAtlasPieces[p].height));
  const auto found = logoAtlasImages(images);
  CHECK(found.ok());
  for (std::size_t p = 0; p < kLogoAtlasPieceCount; ++p) CHECK(found.value[p] == 3 + (kLogoAtlasPieceCount - 1 - p));
  images.pop_back();   // piece 0 has no image any more
  CHECK(!logoAtlasImages(images).ok());
  images.push_back(piece(kLogoAtlasPieces[0].x, kLogoAtlasPieces[0].y, 32, 32));   // an image of the wrong size at piece 0's place
  CHECK(!logoAtlasImages(images).ok());
}

void hashing() {
  const LogoDraw base = buildLogoDraw(settled(), identity()).value;
  CHECK(hashLogoDraw(base) == hashLogoDraw(buildLogoDraw(settled(), identity()).value));
  const auto changes = [&](auto change) {
    LogoDraw other = base;
    change(other);
    return hashLogoDraw(other) != hashLogoDraw(base);
  };
  CHECK(changes([](LogoDraw& d) { d.points[1].x += 0.5f; }));
  CHECK(changes([](LogoDraw& d) { d.points[0].fog = 199; }));
  CHECK(changes([](LogoDraw& d) { d.points.pop_back(); }));
  CHECK(changes([](LogoDraw& d) { d.sprites[0].additive = true; }));
  CHECK(changes([](LogoDraw& d) { d.sprites[0].v1 = 0.5f; }));
  CHECK(changes([](LogoDraw& d) { d.triangles.push_back({}); }));
  CHECK(changes([](LogoDraw& d) { d.parts[4].draw = true; }));
  CHECK(changes([](LogoDraw& d) { d.parts[2].rotationX = 1.0f; }));
  CHECK(changes([](LogoDraw& d) { d.shade = 0.25f; }));
  CHECK(changes([](LogoDraw& d) { d.feedbackAlpha = 1; }));
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runLogoBuildUnit() {
  settledPhase();
  buildUpPhase();
  otherPhasesAndRefusals();
  atlasImages();
  hashing();
  if (g_failures != 0) {
    std::printf("logo_build_unit: %d checks failed\n", g_failures);
    return 1;
  }
  std::printf("logo_build_unit: ok\n");
  return 0;
}
