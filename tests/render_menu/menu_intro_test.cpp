// The opening's layers over made-up data (src/render/menu/menu_intro_layer.h, docs/formats/MENU_INTRO.md 4): what each layer is at a frame (the pictures at their weight and place, the dimming quad, the scan lines'
// ramp, the bars, the plate's alpha, the bodies' windows, the closing mask, the fade box and the cursor), and that a frame with the opening's request keeps one composition in the middle of a wider layer.
// No byte of the game is in it; the match against the oracle's frames is r5.md 5.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "render/menu/menu_intro_layer.h"
#include "render/menu/menu_layer.h"
#include "view/menu_scene_kinds.h"

using namespace kamata::render::menu;
namespace view = kamata::view;
using kamata::render::Blend2d;
using kamata::render::Filter2d;
using kamata::render::Quad2d;
using kamata::render::TextureId;

int g_failures = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                               \
    }                                                             \
  } while (0)

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

MenuIntroArt makeArt() {
  MenuIntroArt art;
  for (std::size_t i = 0; i < art.pictures.size(); ++i) art.pictures[i] = {TextureId{static_cast<std::uint32_t>(100 + i)}, 640, 448};
  art.pictures[1] = {TextureId{101}, 768, 636};
  art.pictures[7] = {TextureId{107}, 296, 420};
  art.hasBodies = true;
  art.bodies.plate = {7, 0.5f, 364.5f, 296.5f, 420.5f};
  return art;
}

const IntroGroup* find(const std::vector<IntroGroup>& groups, std::uint32_t depth) {
  for (const IntroGroup& g : groups)
    if (g.depth == depth) return &g;
  return nullptr;
}
// A group of a list made for the call: the list is kept (until the next such call) so that the pointer stays good.
const IntroGroup* find(std::vector<IntroGroup>&& groups, std::uint32_t depth) {
  static std::vector<IntroGroup> kept;
  kept = std::move(groups);
  return find(kept, depth);
}

void testPictureWeightAndPlace() {
  const MenuIntroArt art = makeArt();
  IntroInput in;
  in.frame = 1000;
  in.slots.push_back({0, 1.0f, 0.0f, 0.0f, 640, 448});
  const auto groups = buildIntroLayers(in, art);
  const IntroGroup* pictures = find(groups, kIntroDepthPictures);
  CHECK(pictures != nullptr && pictures->quads.size() == 1);
  if (pictures == nullptr || pictures->quads.size() != 1) return;
  const Quad2d& q = pictures->quads[0];
  // The picture is centred on the screen and cut to the band: the whole width, rows 96 to 352 of 224 - 224 .. 224 + 224.
  CHECK(near(q.x, 0.0f) && near(q.width, 640.0f) && near(q.y, 96.0f) && near(q.height, 256.0f));
  CHECK(near(q.v0, 96.0f / 448.0f) && near(q.v1, 352.0f / 448.0f) && near(q.u0, 0.0f) && near(q.u1, 1.0f));
  CHECK(q.blend == Blend2d::Additive && q.filter == Filter2d::Point);
  CHECK(near(q.colour.alpha, 1.0f));   // alpha 128, fix 64, two draws of 64 / 128
  // Half the ratio, half the weight; a ratio the fix rounds to nothing draws nothing.
  in.slots[0].ratio = 0.5f;
  CHECK(near(find(buildIntroLayers(in, art), kIntroDepthPictures)->quads[0].colour.alpha, 0.5f));
  in.slots[0].ratio = 0.01f;
  CHECK(find(buildIntroLayers(in, art), kIntroDepthPictures) == nullptr);
  // A position moves the centre by sixteenths in x and eighths of a line in y; what lies beyond the screen's sides is cut and the texture range goes with it.
  in.slots[0] = {1, 1.0f, 0.0f, 8.0f * -48.0f, 768, 636};
  const auto wide = buildIntroLayers(in, art);
  const Quad2d& w = find(wide, kIntroDepthPictures)->quads[0];
  CHECK(w.x >= 0.0f && w.x + w.width <= 640.0f + 1e-3f);
  CHECK(w.u0 > 0.0f && w.u1 < 1.0f);   // the 768-wide picture is cut at both sides
  CHECK(near((w.u1 - w.u0) * 768.0f, w.width));
}

void testFixedLayers() {
  const MenuIntroArt art = makeArt();
  IntroInput in;
  in.frame = 0x400;
  const auto groups = buildIntroLayers(in, art);
  const IntroGroup* dim = find(groups, kIntroDepthDim);
  CHECK(dim != nullptr && dim->quads.size() == 1 && near(dim->quads[0].colour.alpha, 0x34 / 128.0f) && dim->quads[0].colour.red == 0.0f);
  const IntroGroup* lines = find(groups, kIntroDepthScanLines);
  CHECK(lines != nullptr && lines->quads.size() == 64);
  if (lines != nullptr && lines->quads.size() == 64) {
    CHECK(near(lines->quads[0].y, 96.0f) && near(lines->quads[63].y, 96.0f + 4.0f * 63.0f) && near(lines->quads[0].colour.alpha, 8.0f / 128.0f));
  }
  const IntroGroup* bars = find(groups, kIntroDepthBars);
  CHECK(bars != nullptr && bars->quads.size() == 2 && bars->quads[0].blend == Blend2d::Opaque && near(bars->quads[0].height, 96.0f) && near(bars->quads[1].y, 352.0f));
  // The scan lines' strength rises over 0x78 frames, falls over the last, and is nothing at the end; nothing at all is drawn from frame 0x16F8.
  in.frame = 30;
  CHECK(near(find(buildIntroLayers(in, art), kIntroDepthScanLines)->quads[0].colour.alpha, 2.0f / 128.0f));
  in.frame = 0x16F7;
  CHECK(find(buildIntroLayers(in, art), kIntroDepthScanLines) == nullptr);   // (0x16F8 - 0x16F7) / 15 is 0
  in.frame = 0x16F8;
  CHECK(buildIntroLayers(in, art).empty());
}

void testPlate() {
  const MenuIntroArt art = makeArt();
  IntroInput in;
  in.frame = 0x1E0;
  CHECK(find(buildIntroLayers(in, art), kIntroDepthPlate) == nullptr);   // it starts one frame after
  in.frame = 0x1E0 + 45;
  const IntroGroup* rising = find(buildIntroLayers(in, art), kIntroDepthPlate);
  CHECK(rising != nullptr && near(rising->quads[0].colour.alpha, 64.0f / 128.0f) && near(rising->quads[0].x, 336.0f) && near(rising->quads[0].y, 32.0f) && near(rising->quads[0].width, 296.0f));
  CHECK(near(rising->quads[0].v0, 364.5f / 420.0f) && near(rising->quads[0].height, 56.0f));
  in.frame = 0x1000;
  CHECK(near(find(buildIntroLayers(in, art), kIntroDepthPlate)->quads[0].colour.alpha, 1.0f));
  in.frame = 0x16F7;   // frame - 0x1E0 is 0x1517: one frame from the end of the fall
  CHECK(near(find(buildIntroLayers(in, art), kIntroDepthPlate)->quads[0].colour.alpha, 1.0f / 128.0f));
}

void testBoxAndCursor() {
  const MenuIntroArt art = makeArt();
  IntroInput in;
  in.frame = 0x14E0;
  in.boxAlpha = 64;
  in.cursorAlpha = 0x80;
  in.cursorX = 40.0f;
  in.cursorY = 110;
  const auto groups = buildIntroLayers(in, art);
  const IntroGroup* box = find(groups, kIntroDepthBox);
  CHECK(box != nullptr && box->quads[0].blend == Blend2d::Additive && near(box->quads[0].colour.alpha, 0.5f) && near(box->quads[0].colour.red, 0x80 / 255.0f));
  in.boxAlpha = 255;
  CHECK(near(find(buildIntroLayers(in, art), kIntroDepthBox)->quads[0].colour.alpha, 1.0f));   // held at one
  const IntroGroup* cursor = find(groups, kIntroDepthCursor);
  CHECK(cursor != nullptr && cursor->quads.size() == 2);
  if (cursor != nullptr && cursor->quads.size() == 2) {
    CHECK(near(cursor->quads[0].x, 40.0f) && near(cursor->quads[0].y, 110.0f) && near(cursor->quads[0].width, 8.0f) && near(cursor->quads[0].height, 10.0f));
    CHECK(near(cursor->quads[1].x, 39.0f) && near(cursor->quads[1].y, 109.0f) && cursor->quads[1].colour.red > cursor->quads[0].colour.red);   // the light box over the dark one, a pixel up and left
  }
  in.cursorAlpha = 0;
  CHECK(find(buildIntroLayers(in, art), kIntroDepthCursor) == nullptr);
}

// A body's art with one grow record, one pair, labels, panels and a corner mark, all on picture 3 of 100 by 100.
MenuIntroArt bodiesArt() {
  MenuIntroArt art = makeArt();
  art.pictures[3] = {TextureId{103}, 128, 128};
  art.hasBodies = true;
  IntroSpriteArt s{3, 0.5f, 0.5f, 40.5f, 20.5f};
  IntroBodiesArt& b = art.bodies;
  for (IntroGrowArt& g : b.grow) g = {s, s, 0x7800, 0x7F00, 0x100, 0x80, 0x7800u | 0x7F00u << 16, 0x7A00u | 0x8000u << 16};
  for (IntroFixedArt& f : b.pairs) f = {s, 0x7800u | 0x7F00u << 16, 0x7A00u | 0x8000u << 16};
  for (IntroPlacedArt& p : b.labels) p = {s, 1600, 800, 0, 0};
  for (IntroPlacedArt& p : b.panels) p = {s, 1600, 800, 3200, 1600};
  b.corner = {s, 1600, 800, 800, 400};
  b.travelFrom = {4000, 1000, 1000, 1000};
  b.travelTo = {1000, 3000, 5000, 7000};
  b.growStep = 1.0f / 15.0f, b.smoothStep = 3.14159265f / 100.0f, b.smoothBase = -1.57079633f, b.colourStep = 1.0f / 120.0f, b.fadeStep = 1.0f / 80.0f;
  b.closing = s;
  return art;
}

void testBodies() {
  const MenuIntroArt art = bodiesArt();
  IntroInput in;
  // Before the first body starts and after it ends there is nothing of it.
  in.frame = 0x342 + 0xB0 - 1;
  CHECK(find(buildIntroLayers(in, art), kIntroDepthFirstBody) == nullptr);
  in.frame = 0x342 + 0xB0 + 0x128;
  CHECK(find(buildIntroLayers(in, art), kIntroDepthFirstBody) == nullptr);
  // The first piece appears alone, the others every 6 frames: a glow now, the glow and the piece itself from local frame 0x1F on.
  in.frame = 0x342 + 0xB0 + 5;
  const IntroGroup* first = find(buildIntroLayers(in, art), kIntroDepthFirstBody);
  CHECK(first != nullptr && first->quads.size() == 1);
  in.frame = 0x342 + 0xB0 + 6 * 3 + 1;
  first = find(buildIntroLayers(in, art), kIntroDepthFirstBody);
  CHECK(first != nullptr && first->quads.size() == 4);
  // After the pieces have all come in, all eighteen are drawn settled until they have faded.
  in.frame = 0x342 + 0x98 + 0xB0;
  first = find(buildIntroLayers(in, art), kIntroDepthFirstBody);
  CHECK(first != nullptr && first->quads.size() == 18);
  // The second body: three marks of a pair fade in from frame 0x83 of it; the four icons' two sprites each come in later.
  in.frame = 3000 + 0x82 + 10;
  const IntroGroup* second = find(buildIntroLayers(in, art), kIntroDepthBodies);
  CHECK(second != nullptr && second->quads.size() >= 2);
  in.frame = 3000 + 0x1A4 + 0x40;
  second = find(buildIntroLayers(in, art), kIntroDepthBodies);
  CHECK(second != nullptr && second->quads.size() >= 8);
  // The closing line.
  in.frame = 0x1518 + 10;
  CHECK(find(buildIntroLayers(in, art), kIntroDepthBodies) != nullptr);
  in.frame = 0x1518 + 0x1A4;
  CHECK(find(buildIntroLayers(in, art), kIntroDepthBodies) == nullptr);
  // The third body's closing: from frame 0x3C0 of it the band is black but for the mark's rectangle, and at its end nothing.
  in.frame = 0xE88 + 0x3C0 + 10;
  const IntroGroup* mask = find(buildIntroLayers(in, art), kIntroDepthBodies);
  CHECK(mask != nullptr && !mask->quads.empty());
  if (mask != nullptr)
    for (const Quad2d& q : mask->quads) CHECK(q.colour.red == 0.0f && q.colour.green == 0.0f && q.y >= 96.0f - 1e-3f && q.y + q.height <= 352.0f + 1e-3f);
  in.frame = 0xE88 + 0x438;
  CHECK(find(buildIntroLayers(in, art), kIntroDepthBodies) == nullptr);
}

// A frame with the opening's request is one composition: every piece, the text's among them, moves by the same half of the extra width on a wider layer.
void testCentredComposition() {
  MenuLayerArt art;
  art.intro = makeArt();
  view::MenuCallFrame frame;
  view::MenuSceneRequest layers;
  layers.kind = view::kindOf(view::MenuSceneKind::IntroLayers);
  layers.words[view::intro_word::kFrame] = 0x400;
  frame.scenes.push_back(layers);
  const MenuTextLookup text = [](std::uint32_t) { return std::string(); };
  const MenuLayerResult at43 = buildMenuLayer(frame, art, text, 640.0f);
  const MenuLayerResult at219 = buildMenuLayer(frame, art, text, 1120.0f);
  CHECK(!at43.layer.quads.empty() && at43.layer.quads.size() == at219.layer.quads.size());
  const float shift = std::floor((1120.0f - 640.0f) / 2.0f);
  for (std::size_t i = 0; i < at43.layer.quads.size() && i < at219.layer.quads.size(); ++i) CHECK(near(at219.layer.quads[i].x, at43.layer.quads[i].x + shift));
  for (const MenuPiece& piece : at219.pieces) CHECK(piece.anchor == view::MenuAnchor::Centre);
}

// The request's words reach the layers: the cursor sits at the end of the text run drawn on its line (13 when none), and an IntroSlot request becomes a picture quad.
void testRequestsReachTheLayers() {
  MenuLayerArt art;
  art.intro = bodiesArt();
  art.fonts.resize(11);
  MenuFontArt& font = art.fonts[10];
  font.cellWidth = 8, font.cellHeight = 11, font.cellsPerRow = 16, font.texture = TextureId{5};
  font.advance.fill(7);
  view::MenuCallFrame frame;
  frame.textPool = {'A', 'B', 'C', 0};
  view::MenuCall text;
  text.primitive = view::MenuPrimitive::Text;
  text.ints = {10, 13, 99, view::text_ref::runtime(0), 0x80808080u};
  frame.calls.push_back(text);
  view::MenuSceneRequest layers;
  layers.kind = view::kindOf(view::MenuSceneKind::IntroLayers);
  layers.words = {1000, 0, 0x80, 99};
  frame.scenes.push_back(layers);
  view::MenuSceneRequest slot;
  slot.kind = view::kindOf(view::MenuSceneKind::IntroSlot);
  const float ratio = 1.0f;
  std::memcpy(&slot.words[view::intro_word::kRatio], &ratio, sizeof ratio);
  slot.words[view::intro_word::kPicture] = 0, slot.words[view::intro_word::kWidth] = 640, slot.words[view::intro_word::kHeight] = 448;
  frame.scenes.push_back(slot);
  const MenuTextLookup lookup = [](std::uint32_t) { return std::string(); };
  const MenuLayerResult r = buildMenuLayer(frame, art, lookup, 640.0f);
  bool picture = false, cursorAtEnd = false;
  for (const Quad2d& q : r.layer.quads) {
    if (q.blend == Blend2d::Additive && q.texture == TextureId{100}) picture = true;
    if (q.width == 8.0f && q.height == 10.0f && near(q.x, 13.0f + 3 * 7.0f)) cursorAtEnd = true;   // three characters of advance 7 after x 13
  }
  CHECK(picture && cursorAtEnd);
  // On another line, or with no text, the cursor is at the home column.
  frame.scenes[0].words[view::intro_word::kCursorY] = 110;
  const MenuLayerResult home = buildMenuLayer(frame, art, lookup, 640.0f);
  bool atHome = false;
  for (const Quad2d& q : home.layer.quads)
    if (q.width == 8.0f && q.height == 10.0f && near(q.x, 13.0f)) atHome = true;
  CHECK(atHome);
}

}  // namespace

int main() {
  testPictureWeightAndPlace();
  testFixedLayers();
  testPlate();
  testBoxAndCursor();
  testBodies();
  testCentredComposition();
  testRequestsReachTheLayers();
  if (g_failures != 0) {
    std::printf("render_menu_intro_unit: %d failures\n", g_failures);
    return 1;
  }
  std::printf("render_menu_intro_unit: ok\n");
  return 0;
}
