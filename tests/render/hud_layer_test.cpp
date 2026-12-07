// The race HUD's layout, second stage (src/render/hud/hud_layer.h): sprites to quads as the original's sprite routine places and cuts them, the pointer as rectangles on its axis (turned
// as the original turns it: the squeeze of y first, then the turn), the calls left out counted, an art that does not hold together refused. Over made-up art (no byte of the
// game is in it); the picture itself is checked against Fukami's frame by the offscreen draw.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <variant>
#include <vector>

#include "assets/hud/hud_art.h"
#include "check.h"
#include "render/hud/hud_layer.h"
#include "render/hud/hud_layout.h"
#include "render/hud/hud_mesh_draw.h"
#include "render/hud/hud_shapes.h"

using namespace kamata;
using namespace kamata::render;
using namespace kamata::render::hud;

namespace {

constexpr float kHalfPi = 1.5707964f;
// makeArt's pointer is three triangles (the cap's strip of 4 and the arm's of 3), each with the three edges' fringes of two triangles (appendEdgeFringes): the fringes are made last, so drawn first.
constexpr std::size_t kPointerBodies = 3, kPointerFringes = kPointerBodies * 3 * 2, kPointerTriangles = kPointerBodies + kPointerFringes;

assets::HudArt makeArt() {
  assets::HudArt art;
  art.sprites.assign(300, assets::HudArtSprite{});
  art.sheets.resize(2);
  art.sheets[0].width = 512;
  art.sheets[0].height = 256;
  art.sheets[1].width = 128;
  art.sheets[1].height = 64;
  assets::HudArtSprite& digit = art.sprites[0xEE];   // a grid of 40 x 50 cells at (200, 100) of sheet 1, drawn at an offset of (10, 20)
  digit.x = 10;
  digit.y = 20;
  digit.u = 200;
  digit.v = 100;
  digit.width = 40;
  digit.height = 50;
  digit.sheet = 0;
  digit.litSheet = 0;   // the contract: a sprite with a picture has a lit one
  art.sprites[7].width = 8;   // a sprite the kind has no picture for (sheet -1)
  art.sprites[8].sheet = 5;   // a sprite whose picture the art does not have
  art.needle.rule.low = 0;
  art.needle.rule.high = 10000;
  art.needle.rule.slopeBelow = art.needle.rule.slopeMiddle = art.needle.rule.slopeAbove = kHalfPi / 1000.0f;   // 1,000 revs are a quarter turn
  art.needle.strips.push_back({{{-30, -30, 0, 1}, {30, -30, 0, 1}, {30, 30, 0, 1}, {-30, 30, 0, 1}}});   // the cap
  art.needle.strips.push_back({{{-480, 100, 0, 0}, {160, 0, 0, 0}, {0, 40, 0, 0}}});                                // the arm to the left (a little below), the counterweight to the right, one triangle
  art.hub = {541.0f, 360.0f, 2.0f};
  assets::HudFont name;   // the name font the lap and gain signs need (a made-up grid)
  name.id = assets::kNameFont;
  name.cellWidth = name.cellHeight = 16;
  name.cellsPerRow = 16;
  name.sheet = 0;
  art.fonts.push_back(name);
  art.colours.assign(assets::kHudColourWords, 0x80404040u);   // a made-up colour table: every word grey; the words the HUD reads from it are set by the tests that read them
  art.colours[0] = 0x800000FEu, art.colours[1] = 0x80333333u;     // the pointer's arm and cap, unlit (bytes red, green, blue, alpha 0x80: red, grey)
  art.colours[0x10] = 0x803500E6u, art.colours[0x11] = 0x800F0C19u;   // and lit
  return art;
}

// The mesh text (hud.md 9.6): the glyphs are placed at the cursor, which moves by both characters' advances and a constant, times the scale; a space only advances; the scale and the characters
// are checked.
void theMeshTextPlacesGlyphsAtTheCursor() {
  assets::HudArt art = makeArt();
  art.meshFont.glyphs.resize(assets::kMeshGlyphs);
  art.meshFont.glyphs['A' - 0x21] = {{{{0, 0, 0, 64}, {160, 0, 0, 64}, {0, -160, 0, 64}}}};   // one triangle of 10 by 10 units at scale 1
  art.meshFont.advance['A' - 0x20] = 20.0f;
  art.meshFont.advance[0] = 10.0f;   // the space
  art.message.scales = {1.0f, 2.0f, 3.0f};
  const draw::MeshText call{1, 100, 50, "A A", ColourRef{true, 0xE3, 0x40}};
  const auto layer = toLayer2d({call}, art, view::HudFacts{});
  CHECK(layer.ok() && layer.value.layer.triangles.size() == 2);
  if (!layer.ok() || layer.value.layer.triangles.size() != 2) return;
  const Triangle2d& second = layer.value.layer.triangles[0];   // the layer is drawn last to first (hud.md 9.2)
  const Triangle2d& first = layer.value.layer.triangles[1];
  const float cursor = 100.0f + 2.0f * (20.0f + 10.0f + 180.0f) * 2.0f * 0.03125f;   // scale 2: past 'A' and the space (each pair's sum), 26.25
  CHECK(first.x0 == 100.0f && first.y0 == 50.0f && first.x1 == 120.0f && first.x2 == 100.0f);                 // 160 sixteenths at scale 2 is 20 pixels
  CHECK(std::fabs(first.y2 - (50.0f - 160.0f / 16.0f * 2.0f * 0.92f)) < 1e-4f);                               // the y is squeezed by 0.92
  CHECK(std::fabs(second.x0 - cursor) < 1e-4f && std::fabs(second.x1 - (cursor + 20.0f)) < 1e-4f);
  CHECK(std::fabs(first.colour0.red - 240.0f / 255.0f) < 1e-5f && std::fabs(first.colour0.alpha - 0.5f) < 1e-6f);   // bytes over 255, alpha 0x40 of 0x80
  CHECK(!toLayer2d({draw::MeshText{6, 0, 0, "A", ColourRef{true, 0xE3, 0x80}}}, art, view::HudFacts{}).ok());   // a scale the art does not have
  CHECK(!toLayer2d({draw::MeshText{0, 0, 0, std::string("A\x01"), ColourRef{true, 0xE3, 0x80}}}, art, view::HudFacts{}).ok());   // a character with no advance
}

// The countdown's numeral and GO (hud.md 9.14): a glyph placed by the pose (the squeeze, the 16.25-unit lift, the turns, the scale, the position), the slant (x less y over 4), the GO's minus
// half width (the terminator's word included) and the cursor; the layer's reversal (the first call on top).
void thePosedTextPlacesGlyphsByThePose() {
  assets::HudArt art = makeArt();
  art.meshFont.glyphs.resize(assets::kMeshGlyphs);
  art.meshFont.glyphs['A' - 0x21] = {{{{0, 0, 0, 64}, {160, 0, 0, 64}, {0, -160, 0, 64}}}};   // one triangle of 10 by 10 units at scale 1
  art.meshFont.advance['A' - 0x20] = 20.0f;
  art.meshFont.advance[0] = 10.0f;
  art.meshFont.terminatorAdvance = 30.0f;
  const draw::PosedText flat{.scale = 2.0f, .x = 100.0f, .y = 50.0f, .text = "A", .colour = ColourRef{true, 0x6F, 0x80}};
  auto layer = toLayer2d({flat}, art, view::HudFacts{});
  CHECK(layer.ok() && layer.value.layer.triangles.size() == 1);
  if (!layer.ok() || layer.value.layer.triangles.size() != 1) return;
  const Triangle2d& t = layer.value.layer.triangles[0];
  CHECK(std::fabs(t.x0 - 100.0f) < 1e-4f && std::fabs(t.y0 - (50.0f + 16.25f * 2.0f)) < 1e-4f);                                  // the origin sits 16.25 units down: the glyph is centred
  CHECK(std::fabs(t.x1 - 120.0f) < 1e-4f && std::fabs(t.y1 - t.y0) < 1e-4f);                                                      // 10 units across at scale 2
  CHECK(std::fabs(t.y2 - (50.0f + (16.25f - 10.0f * 0.92f) * 2.0f)) < 1e-4f && std::fabs(t.x2 - 100.0f) < 1e-4f);                // the squeeze, then the lift
  CHECK(std::fabs(t.colour0.red - 222.0f / 255.0f) < 1e-5f && std::fabs(t.colour0.alpha - 1.0f) < 1e-6f);                         // the light layer's bytes over 255
  const draw::PosedText slanted{.scale = 2.0f, .x = 100.0f, .y = 50.0f, .slant = true, .text = "A", .colour = ColourRef{true, 0x6F, 0x80}};
  const Triangle2d s = toLayer2d({slanted}, art, view::HudFacts{}).value.layer.triangles[0];
  CHECK(std::fabs(s.x2 - (100.0f + 40.0f / 16.0f * 2.0f)) < 1e-4f && std::fabs(s.x1 - 120.0f + 0.0f) < 1e-4f);                   // the top vertex (0, -160): x less -160 / 4 is 40 sixteenths
  draw::PosedText turned = flat;
  turned.turnY = 1.5707964f;   // a quarter turn about y: every x falls onto the pose's x
  const Triangle2d q = toLayer2d({turned}, art, view::HudFacts{}).value.layer.triangles[0];
  CHECK(std::fabs(q.x0 - 100.0f) < 1e-3f && std::fabs(q.x1 - 100.0f) < 1e-3f && std::fabs(q.y1 - q.y0) < 1e-3f);
  draw::PosedText centred = flat;
  centred.centred = true;
  centred.text = "AA";
  const float half = -((20.0f + 90.0f) * 2.0f * 0.0625f + (30.0f + 90.0f) * 2.0f * 0.0625f) * 0.5f;   // the second glyph, then the terminator's word
  const auto two = toLayer2d({centred}, art, view::HudFacts{});
  CHECK(two.ok() && two.value.layer.triangles.size() == 2 && std::fabs(two.value.layer.triangles[1].x0 - (100.0f + half)) < 1e-3f);
  CHECK(!toLayer2d({draw::PosedText{.scale = 1.0f, .text = std::string("A\x01")}}, art, view::HudFacts{}).ok());   // a character the font has no advance for
}

// A dash of the ring (hud.md 9.14): three strips of two triangles at the three layers' centres, the light layer on top (the layer is reversed), the arc from the first dash's half turn.
void aDashIsThreeStripsAndTheLightIsOnTop() {
  assets::HudArt art = makeArt();
  assets::HudCountdown& countdown = art.countdown;
  countdown.ringDegree = 0.017453292f;
  countdown.ringStep = 14.4f;
  countdown.ringHalfTurn = 3.1415927f;
  countdown.ringSqueeze = 0.96f;
  countdown.ringLength = 0.3f;
  const draw::Dash dash{0, 80, {ColourRef{true, 0x6D, 0x13}, ColourRef{true, 0x6E, 0x40}, ColourRef{true, 0x6F, 0x80}}};
  const auto layer = toLayer2d({dash}, art, view::HudFacts{});
  CHECK(layer.ok() && layer.value.layer.triangles.size() == 6);
  if (!layer.ok() || layer.value.layer.triangles.size() != 6) return;
  const auto& tris = layer.value.layer.triangles;
  // The layer reverses the call's six triangles: they read light, light, grey, grey, shadow, shadow from the front of the list to the back, each strip's first triangle (corners 0, 1, 2) last of its two.
  CHECK(tris[1].colour0.red == 0.0f && std::fabs(tris[1].colour0.alpha - 19.0f / 128.0f) < 1e-6f);                      // the shadow first (black, alpha 19)
  CHECK(std::fabs(tris[3].colour0.red - 127.0f / 255.0f) < 1e-5f && std::fabs(tris[5].colour0.red - 222.0f / 255.0f) < 1e-5f);   // then the grey, then the light on top
  // The light layer is centred at (320, 220): the first dash starts at 180 degrees, so its outer end is 106 (80 times 4 / 3) to the left and the inner end 80.
  CHECK(std::fabs(tris[5].x0 - (320.0f - 106.0f)) <= 1.0f && std::fabs(tris[5].x1 - (320.0f - 80.0f)) <= 1.0f);
  CHECK(std::fabs(tris[5].y0 - 220.0f) <= 1.0f);                                                                          // on the horizontal through the centre
  CHECK(std::fabs(tris[1].x0 - tris[5].x0 - 8.0f) <= 1.0f && std::fabs(tris[1].y0 - tris[5].y0 - 6.0f) <= 1.0f);          // the shadow 8 across and 6 down from the light
  CHECK(tris[5].y2 < tris[5].y0 && tris[5].blend == Blend2d::Alpha);                                                       // the arc runs on past the half turn: up the screen at the left

}

// The panel behind a sign is one textured quad of the art's row (at its offset and one above it, the texels one to one), tinted by the immediate colour word over 0x80.
void aPanelIsOneTexturedQuad() {
  assets::HudArt art = makeArt();
  art.signPanel.row = {0, 0, 344, 0, 0, 384, 104};
  art.signPanel.sheet = 0;
  const auto layer = toLayer2d({draw::Panel{ColourRef{false, 0x40606060u}}}, art, view::HudFacts{});
  CHECK(layer.ok() && layer.value.layer.quads.size() == 1);
  if (!layer.ok() || layer.value.layer.quads.size() != 1) return;
  const Quad2d& quad = layer.value.layer.quads[0];
  CHECK(quad.x == 0.0f && quad.y == 343.0f && quad.width == 384.0f && quad.height == 104.0f && quad.texture == hudTextureId(0));
  CHECK(quad.u0 == 0.0f && quad.u1 == 384.0f / 512.0f && quad.v1 == 104.0f / 256.0f);
  CHECK(std::fabs(quad.colour.red - 0.75f) < 1e-6f && std::fabs(quad.colour.alpha - 0.5f) < 1e-6f);
  CHECK(!toLayer2d({draw::Panel{ColourRef{false, 0x40606060u}}}, makeArt(), view::HudFacts{}).ok());   // an art with no panel picture
}

void aSpriteIsOneQuadOfItsSheet() {
  const assets::HudArt art = makeArt();
  const std::vector<HudDraw> draws = {draw::Sprite{0xEE, 0x1E6, 0x18, 4, 1, ColourRef{false, 0x80808080u}}};
  const auto layer = toLayer2d(draws, art, view::HudFacts{});
  CHECK(layer.ok() && layer.value.layer.quads.size() == 1);
  if (!layer.ok() || layer.value.layer.quads.size() != 1) return;
  const Quad2d& q = layer.value.layer.quads[0];
  // At the call's position plus the sprite's offset plus one; the cell (4, 1) of 40 x 50.
  CHECK(q.x == 0x1E6 + 10 + 1 && q.y == 0x18 + 20 + 1 && q.width == 40.0f && q.height == 50.0f);
  CHECK(q.u0 == (200.0f + 160.0f) / 512.0f && q.v0 == (100.0f + 50.0f) / 256.0f && q.u1 == (200.0f + 200.0f) / 512.0f && q.v1 == (100.0f + 100.0f) / 256.0f);   // the cell's own rectangle: pixel i reads texel i, at any scale of the layer
  CHECK(q.texture == hudTextureId(0) && q.blend == Blend2d::Alpha && q.angle == 0.0f && q.filter == Filter2d::Point);
  CHECK(q.colour.red == 1.0f && q.colour.alpha == 1.0f);
  // A second picture has the next id.
  assets::HudArt two = art;
  two.sprites[0xEE].sheet = 1;
  const auto second = toLayer2d(draws, two, view::HudFacts{});
  CHECK(second.ok() && second.value.layer.quads[0].texture == hudTextureId(1) && hudTextureId(1) != hudTextureId(0));
}

void immediateColoursDivideBy128AndClamp() {
  const assets::HudArt art = makeArt();
  const std::vector<HudDraw> draws = {draw::Sprite{0xEE, 0, 0, 0, 0, ColourRef{false, 0x60101010u}}, draw::Sprite{0xEE, 0, 0, 0, 0, ColourRef{false, 0x80FE4080u}}};
  const auto layer = toLayer2d(draws, art, view::HudFacts{});
  CHECK(layer.ok() && layer.value.layer.quads.size() == 2);
  if (!layer.ok() || layer.value.layer.quads.size() != 2) return;
  const Rgba c = layer.value.layer.quads[1].colour;   // the list's first call is the last quad: the first call is on top (hud.md 9.2)
  CHECK(c.red == 16.0f / 128.0f && c.alpha == 96.0f / 128.0f);
  const Rgba d = layer.value.layer.quads[0].colour;
  CHECK(d.red == 1.0f && d.green == 64.0f / 128.0f && d.blue == 1.0f && d.alpha == 1.0f);   // 0xFE of 0x80 is clamped to 1
}

void tableColoursAreDesignedOnes() {
  const assets::HudArt art = makeArt();
  const std::vector<HudDraw> draws = {draw::Sprite{0xEE, 0, 0, 0, 0, ColourRef{true, 0xE8}}, draw::Sprite{0xEE, 0, 0, 0, 0, ColourRef{true, 0xEA}}, draw::Sprite{0xEE, 0, 0, 0, 0, ColourRef{true, 0xEB}}};
  const auto layer = toLayer2d(draws, art, view::HudFacts{});
  CHECK(layer.ok() && layer.value.layer.quads.size() == 3);
  if (!layer.ok() || layer.value.layer.quads.size() != 3) return;
  const auto& q = layer.value.layer.quads;
  const auto glow = toLayer2d({draw::Sprite{0xEE, 0, 0, 0, 0, ColourRef{true, 0xE6}}}, art, view::HudFacts{});
  CHECK(glow.ok() && glow.value.layer.quads.size() == 1 && glow.value.layer.quads[0].colour.red > 0.9f && glow.value.layer.quads[0].colour.green > 0.4f && glow.value.layer.quads[0].colour.green < 0.7f);   // the TIME UP glow is orange
  CHECK(q[2].colour.red > q[2].colour.blue && q[1].colour.red > 0.8f && q[1].colour.green < 0.3f && std::fabs(q[0].colour.red - q[0].colour.green) < 0.02f && q[0].colour.alpha == 1.0f);   // labels amber, highlight red, text white
}

// The gain sign's four chaser icons (the Pac-Man ghosts, words 0xDC to 0xDF), its arrow (0xED), the leader's and rivals' map words (0xD0 to 0xD4) and the two-player rules (0xF6) are the art's
// colour table words, each its own (issue 10: the four chasers all drew the arrow's yellow). Over a made-up table.
void theTableWordsTheHudReadsComeFromTheArtsTable() {
  assets::HudArt art = makeArt();
  const std::uint32_t ids[] = {0xDC, 0xDD, 0xDE, 0xDF, 0xED, 0xD0, 0xD1, 0xD2, 0xD3, 0xD4, 0xF6};
  std::vector<HudDraw> draws;
  std::uint32_t red = 0;
  for (const std::uint32_t id : ids) {
    art.colours[id] = 0x80000000u | (red += 8);   // alpha 0x80, red 8, 16, 24, ... (blue and green zero)
    draws.push_back(draw::Sprite{0xEE, 0, 0, 0, 0, ColourRef{true, id}});
  }
  const auto layer = toLayer2d(draws, art, view::HudFacts{});
  CHECK(layer.ok() && layer.value.layer.quads.size() == std::size(ids));
  if (!layer.ok() || layer.value.layer.quads.size() != std::size(ids)) return;
  const auto& q = layer.value.layer.quads;   // the layer is drawn last to first: the quads are in the reverse of the list
  for (std::size_t i = 0; i < std::size(ids); ++i) {
    const Quad2d& quad = q[std::size(ids) - 1 - i];
    CHECK(quad.colour.red == static_cast<float>(8 * (i + 1)) / 128.0f && quad.colour.green == 0.0f && quad.colour.blue == 0.0f && quad.colour.alpha == 1.0f);
  }
}

// An art without the whole colour table is refused, not drawn with a stand-in colour.
void anArtWithoutTheColourTableIsRefused() {
  assets::HudArt art = makeArt();
  art.colours.resize(assets::kHudColourWords - 1);
  CHECK(!toLayer2d({draw::Sprite{0xEE, 0, 0, 0, 0, ColourRef{true, 0xDC}}}, art, view::HudFacts{}).ok());
  art.colours.clear();
  const auto none = toLayer2d({}, art, view::HudFacts{});
  CHECK(!none.ok() && none.error.find("colour table") != std::string::npos);
}

void whatIsNotDrawnIsCountedAndABadArtIsRefused() {
  const assets::HudArt art = makeArt();
  const std::vector<HudDraw> draws = {draw::Sprite{7, 0, 0, 0, 0, ColourRef{}}, draw::Upload{}, draw::Upload{}, draw::Map{}};
  const auto layer = toLayer2d(draws, art, view::HudFacts{});
  CHECK(layer.ok() && layer.value.layer.quads.empty());
  if (layer.ok()) {
    const HudSkips& s = layer.value.skipped;
    CHECK(s.spritesWithoutSheet == 1 && s.uploads == 2 && s.maps == 1);
  }
  CHECK(!toLayer2d({draw::Sprite{400, 0, 0, 0, 0, ColourRef{}}}, art, view::HudFacts{}).ok());   // outside the table
  CHECK(!toLayer2d({draw::Sprite{-1, 0, 0, 0, 0, ColourRef{}}}, art, view::HudFacts{}).ok());
  CHECK(!toLayer2d({draw::Map{0, ColourRef{}, view::kMapMarkers}}, art, view::HudFacts{}).ok());   // a marker outside the facts' markers is refused (D112)
  CHECK(!toLayer2d({draw::Map{0, ColourRef{}, -1}}, art, view::HudFacts{}).ok());
  CHECK(!toLayer2d({draw::Sprite{8, 0, 0, 0, 0, ColourRef{}}}, art, view::HudFacts{}).ok());     // a picture the art does not have
}

// The pointer is the mesh as triangles (formats/HUD.md 5): a strip of n vertices is n - 2 triangles over consecutive vertices, each vertex placed by the original's matrix and coloured by its index.
void thePointerIsTheMeshAsTriangles() {
  assets::HudArt art = makeArt();
  art.needle.strips[1].vertices[0] = {-480, 0, 0, 0};   // an arm along the axis, for the plain places
  view::HudFacts hud;
  hud.revs = 0;   // the angle is zero: the arm lies to the left of the hub
  const auto layer = toLayer2d({draw::Pointer{0}}, art, hud);
  CHECK(layer.ok() && layer.value.layer.triangles.size() == kPointerTriangles && layer.value.layer.quads.empty());   // the cap's strip of 4 is 2 triangles, the arm's strip of 3 is 1, and each has its three edge fringes
  if (!layer.ok() || layer.value.layer.triangles.size() != kPointerTriangles) return;
  const Triangle2d* const t = layer.value.layer.triangles.data() + kPointerFringes;   // the fringes were made last, so they are drawn first
  // Drawn last to first: the arm's triangle, then the cap's second and first.
  CHECK(t[0].x0 == 541.0f - 480.0f * 2.0f / 16.0f && t[0].y0 == 360.0f);                           // vertex (-480, 0): 60 pixels to the left of the hub
  CHECK(t[0].x1 == 541.0f + 160.0f * 2.0f / 16.0f && t[0].y1 == 360.0f);                           // vertex (160, 0): 20 pixels to the right
  CHECK(std::fabs(t[0].y2 - (360.0f + 40.0f * 0.92f * 2.0f / 16.0f)) < 1e-3f && t[0].x2 == 541.0f);   // vertex (0, 40): squeezed by 0.92 and below the hub
  CHECK(t[0].colour0.red > 0.5f && t[0].colour0.red == t[0].colour1.red && t[0].colour2.red == t[0].colour0.red);   // the pointer's colour index
  CHECK(t[1].colour0.red < 0.3f && t[2].colour0.red < 0.3f && t[1].colour0.blue == t[1].colour0.red);               // the cap's: grey
  CHECK(t[2].x0 == 541.0f - 30.0f * 2.0f / 16.0f && t[2].y0 < 360.0f);                                          // the cap's first corner (-30, -30), squeezed
  hud.lit = true;
  const auto lit = toLayer2d({draw::Pointer{0}}, art, hud);
  CHECK(lit.ok() && lit.value.layer.triangles.size() == kPointerTriangles);
  if (lit.ok() && lit.value.layer.triangles.size() == kPointerTriangles) {
    const Triangle2d* const l = lit.value.layer.triangles.data() + kPointerFringes;
    CHECK(l[0].colour0.red != t[0].colour0.red || l[0].colour0.blue != t[0].colour0.blue);   // the lit pointer is the other colour (the table's word of the lit set)
    CHECK(l[2].colour0.red != t[2].colour0.red || l[2].colour0.green != t[2].colour0.green);   // and its cap another
  }
}

// The chip's edge anti-aliasing as the oracle's renderer draws it: each edge of a triangle is extended one native pixel outward (two rows down or up for an edge that runs mostly across, one column for the
// others), the colour kept and the alpha falling from the edge's to zero; a triangle with no area has none.
void anEdgeIsExtendedOneNativePixelOutwardWithTheAlphaFallingToZero() {
  Layer2d layer;
  Triangle2d body;   // (0,0), (20,0), (0,10): the top edge runs across, the left edge runs down, the hypotenuse runs across and down
  body.x0 = 0.0f, body.y0 = 0.0f, body.x1 = 20.0f, body.y1 = 0.0f, body.x2 = 0.0f, body.y2 = 10.0f;
  body.colour0 = body.colour1 = body.colour2 = Rgba{1.0f, 0.0f, 0.0f, 1.0f};
  layer.triangles.push_back(body);
  Triangle2d flat = body;   // no area: three corners on a line
  flat.x1 = 10.0f, flat.y1 = 0.0f, flat.x2 = 20.0f, flat.y2 = 0.0f;
  layer.triangles.push_back(flat);
  appendEdgeFringes(layer, 0);
  CHECK(layer.triangles.size() == 2 + 6);   // the flat one adds nothing; the other adds two triangles for each of its three edges
  if (layer.triangles.size() != 2 + 6) return;
  const Triangle2d& top = layer.triangles[2];   // the edge (0,0)-(20,0): outward is up, two rows
  CHECK(top.y2 == -2.0f && top.x2 == 20.0f && top.colour0.alpha == 1.0f && top.colour1.alpha == 1.0f && top.colour2.alpha == 0.0f && top.colour2.red == 1.0f);
  const Triangle2d& left = layer.triangles[6];   // the edge (0,10)-(0,0): outward is to the left, one column
  CHECK(left.x2 == -1.0f && left.y2 == 0.0f && left.colour2.alpha == 0.0f);
}

void aQuarterTurnPointsTheArmUpAndSqueezesBeforeTurning() {
  const assets::HudArt art = makeArt();   // the arm's first vertex is (-480, 100) sixteenths
  view::HudFacts hud;
  hud.revs = 1000;   // a quarter turn clockwise on the screen
  const auto layer = toLayer2d({draw::Pointer{0}}, art, hud);
  CHECK(layer.ok() && layer.value.layer.triangles.size() == kPointerTriangles);
  if (!layer.ok() || layer.value.layer.triangles.size() != kPointerTriangles) return;
  const Triangle2d& arm = layer.value.layer.triangles[kPointerFringes];
  // The original squeezes y (100 becomes 92) and then turns: (-480, 92) a quarter turn is (-92, -480): up and a little left, 12 pixels left of the hub and 60 above. Turning first and
  // squeezing after would put it at 56.6 pixels.
  CHECK(std::fabs(arm.x0 - (541.0f - 92.0f * 2.0f / 16.0f)) < 0.01f);
  CHECK(std::fabs(arm.y0 - (360.0f - 480.0f * 2.0f / 16.0f)) < 0.01f);
}

// A lit car draws a sprite from the picture of the panel files' other palette order (hud.md 9.3). The second half is a defensive path the art's contract rules out (a sheet without a lit sheet): the sprite is skipped and counted.
void aLitCarSeesTheLitPicture() {
  assets::HudArt art = makeArt();
  art.sprites[0xEE].litSheet = 1;
  art.sprites[0xEF].width = 8;
  art.sprites[0xEF].sheet = 0;
  art.sprites[0xEF].litSheet = -1;
  const std::vector<HudDraw> draws = {draw::Sprite{0xEE, 0, 0, 0, 0, ColourRef{false, 0x80808080u}}};
  view::HudFacts hud;
  const auto unlit = toLayer2d(draws, art, hud);
  hud.lit = true;
  const auto lit = toLayer2d(draws, art, hud);
  CHECK(unlit.ok() && lit.ok() && unlit.value.layer.quads.size() == 1 && lit.value.layer.quads.size() == 1);
  if (!unlit.ok() || !lit.ok() || unlit.value.layer.quads.empty() || lit.value.layer.quads.empty()) return;
  CHECK(unlit.value.layer.quads[0].texture == hudTextureId(0) && lit.value.layer.quads[0].texture == hudTextureId(1));
  const auto missing = toLayer2d({draw::Sprite{0xEF, 0, 0, 0, 0, ColourRef{false, 0x80808080u}}}, art, hud);
  CHECK(missing.ok() && missing.value.layer.quads.empty() && missing.value.skipped.spritesWithoutSheet == 1);
}

// The first thing the list draws is on top (hud.md 9.2): the calls come out last to first, each call's own quads in their own order.
void theFirstCallIsOnTop() {
  const assets::HudArt art = makeArt();
  const ColourRef white{false, 0x80808080u}, shadow{false, 0x60101010u};
  // The place digit as the list sends it: the digit, then its shadow six pixels away.
  const std::vector<HudDraw> pair = {draw::Sprite{0xEE, 0, 0, 0, 0, white}, draw::Sprite{0xEE, 6, 6, 0, 0, shadow}};
  const auto digit = toLayer2d(pair, art, view::HudFacts{});
  CHECK(digit.ok() && digit.value.layer.quads.size() == 2);
  if (!digit.ok() || digit.value.layer.quads.size() != 2) return;
  CHECK(digit.value.layer.quads[0].colour.alpha < 1.0f && digit.value.layer.quads[0].x == 6 + 10 + 1);   // the shadow first (behind)
  CHECK(digit.value.layer.quads[1].colour.alpha == 1.0f && digit.value.layer.quads[1].x == 10 + 1);
  // A pointer first, a sprite, then a line and a rows panel: the layer is the original's order reversed, so the panel's quads come out last to first, then the line's, the sprite, and
  // the pointer (triangles, drawn after every quad).
  const std::vector<HudDraw> draws = {draw::Pointer{0}, draw::Sprite{0xEE, 0, 0, 0, 0, white}, draw::Line{10, 20}, draw::Rows{0, 96}};
  const auto layer = toLayer2d(draws, art, view::HudFacts{});
  CHECK(layer.ok());
  if (!layer.ok()) return;
  Layer2d rows, line;
  appendRows(rows, draw::Rows{0, 96});
  appendLine(line, draw::Line{10, 20});
  const auto& quads = layer.value.layer.quads;
  const std::size_t r = rows.quads.size(), l = line.quads.size();
  CHECK(quads.size() == r + l + 1);   // the pointer is triangles
  if (quads.size() != r + l + 1) return;
  for (std::size_t i = 0; i < r; ++i) CHECK(quads[i].x == rows.quads[r - 1 - i].x && quads[i].y == rows.quads[r - 1 - i].y && quads[i].width == rows.quads[r - 1 - i].width);
  for (std::size_t i = 0; i < l; ++i) CHECK(quads[r + i].x == line.quads[l - 1 - i].x && quads[r + i].y == line.quads[l - 1 - i].y);
  CHECK(rows.quads.front().height == 2.0f && rows.quads.back().height != 2.0f);   // appendRows: the rule first, the band after: the rule ends on top
  CHECK(quads[r + l].texture == hudTextureId(0));                                    // the sprite
  CHECK(layer.value.layer.triangles.size() == 1 + kPointerTriangles && layer.value.layer.triangles[0].x0 == 158.0f && layer.value.layer.triangles.back().colour0.red < 0.3f);   // the rows panel's corner first, the pointer's last triangle (the cap's first) last: the first call is on top
}

// A marker is one triangle of the car's place on the map (hud.md 9.4): over the row's offset and scale, the corners turned by the car's matrix, each cut to a whole pixel, as the original does.
void aMarkerIsATriangleOfTheCarsPlaceOnTheMap() {
  assets::HudArt art = makeArt();
  art.mapMarkers = {95, 10, 170.0f};
  view::HudFacts hud;
  hud.markers[0] = {true, -9350.0f, -7650.0f, 1.0f, 0.0f, 0.0f, 1.0f};   // x over 170 is -55, -z over 170 is 45; the identity turn
  const std::vector<HudDraw> draws = {draw::Map{0, ColourRef{true, 0xE2}, 0}, draw::Map{0, ColourRef{true, 0xD0}, 1}, draw::Map{0, ColourRef{true, 0xD0}, 2}};
  const auto layer = toLayer2d(draws, art, hud);
  CHECK(layer.ok() && layer.value.layer.triangles.size() == 1 && layer.value.skipped.maps == 2);   // a marker with no car, or none of that number, is counted and not drawn
  if (!layer.ok() || layer.value.layer.triangles.size() != 1) return;
  const Triangle2d& t = layer.value.layer.triangles[0];
  CHECK(t.x0 == 34.0f && t.y0 == 60.0f && t.x1 == 46.0f && t.y1 == 60.0f && t.x2 == 40.0f && t.y2 == 47.0f);   // (95 - 55 + corner, 10 + 45 + corner): the corners (-6, 5), (6, 5), (0, -8)
  CHECK(t.colour0.red == t.colour1.red && t.colour1.red == t.colour2.red && t.colour0.red > 0.7f && t.colour0.blue < 0.1f);   // the player's marker is red, one colour at the three corners
  hud.markers[0] = {true, -9350.0f, -7650.0f, 0.0f, 1.0f, -1.0f, 0.0f};   // a quarter turn: x' = -cz, z' = cx
  const auto turned = toLayer2d({draw::Map{0, ColourRef{true, 0xE2}, 0}}, art, hud);
  CHECK(turned.ok() && turned.value.layer.triangles.size() == 1 && turned.value.layer.triangles[0].x2 == 48.0f && turned.value.layer.triangles[0].y2 == 55.0f);   // the apex (0, -8): across 8, down 0
}

// The two-player race (K6 M4): a marker is moved down by the player's rows and the map's offset (`0x253568`), a sprite the table puts below the first half is drawn 0xE0 rows up (`0x252CC0`), and each
// half's layer is the player's half of the screen taken at twice the size (the pass maps 448 rows over the half's height).
void theTwoPlayerRaceMovesItsMarkersAndSpritesAndTakesAHalf() {
  assets::HudArt art = makeArt();
  art.mapMarkers = {95, 10, 170.0f};
  view::HudFacts hud;
  hud.raceMode = kamata::core::RaceMode::TwoPlayers;
  hud.markers[0] = {true, -9350.0f, -7650.0f, 1.0f, 0.0f, 0.0f, 1.0f};
  const auto layer = toLayer2d({draw::Map{1, ColourRef{true, 0xE2}, 0}}, art, hud);
  CHECK(layer.ok() && layer.value.layer.triangles.size() == 1);
  if (layer.ok() && layer.value.layer.triangles.size() == 1) CHECK(layer.value.layer.triangles[0].y0 == 60.0f + 224.0f + 0x72);   // the one-player marker's 60 plus the player's rows and 0x72
  assets::HudArt sprites = makeArt();
  const auto at = [&](std::int16_t spriteY, kamata::core::RaceMode mode) {
    sprites.sprites[0xEE].y = spriteY;
    view::HudFacts facts;
    facts.raceMode = mode;
    const auto out = toLayer2d({draw::Sprite{0xEE, 0, 300, 0, 0, ColourRef{}}}, sprites, facts);
    return out.ok() && !out.value.layer.quads.empty() ? out.value.layer.quads[0].y : -1.0f;
  };
  CHECK(at(0xE1, kamata::core::RaceMode::TwoPlayers) == 300.0f - 0xDF + 0xE1 && at(0xE0, kamata::core::RaceMode::TwoPlayers) == 300.0f + 1.0f + 0xE0);   // over 0xE0: up; the others +1
  CHECK(at(0xE1, kamata::core::RaceMode::GrandPrix) == 300.0f + 1.0f + 0xE1);
}

// Text is one quad a glyph: the cell of the font's grid for the character, the cursor moved by the character's advance; a font the art lacks is refused; a stroke is a thin line whose colour is
// bytes (the table's colour over 255 where a textured one is over 128).
void textIsOneQuadAGlyphAndAStrokeIsALine() {
  assets::HudArt art = makeArt();
  assets::HudFont font;
  font.id = 0x10;
  font.u = 0;
  font.v = 240;
  font.cellWidth = 20;
  font.cellHeight = 20;
  font.cellsPerRow = 12;
  font.sheet = 0;
  for (std::size_t c = 0; c < font.advance.size(); ++c) font.advance[c] = static_cast<std::uint8_t>(10 + c % 3);
  art.fonts.push_back(font);
  const auto layer = toLayer2d({draw::Text{0x10, 65, 376, "AB C", ColourRef{true, 0xEC, 0x40}}}, art, view::HudFacts{});
  CHECK(layer.ok() && layer.value.layer.quads.size() == 4);   // the space is a glyph too: the first cell
  if (!layer.ok() || layer.value.layer.quads.size() != 4) return;
  const auto& q = layer.value.layer.quads;   // the layer draws last to first: the string's first glyph is the last quad
  const Quad2d& a = q[3];
  CHECK(a.x == 65.0f && a.y == 376.0f && a.width == 20.0f && a.height == 20.0f);
  CHECK(a.u0 == 180.0f / 512.0f && a.v0 == 280.0f / 256.0f);   // 'A' is character 0x41: index 33, column 9, row 2 of a grid of 12 at (0, 240)
  CHECK(q[2].x == 65.0f + 10 + (0x41 - 0x20) % 3);                                           // the cursor moved by the advance of 'A'
  CHECK(a.colour.alpha == 0.5f && a.filter == Filter2d::Point && a.texture == hudTextureId(0));
  CHECK(!toLayer2d({draw::Text{0x11, 0, 0, "A", ColourRef{}}}, art, view::HudFacts{}).ok());   // a font the art does not have
  const auto stroke = toLayer2d({draw::Stroke{26, 391, 254, ColourRef{true, 0xE8}}}, art, view::HudFacts{});
  CHECK(stroke.ok() && stroke.value.layer.quads.size() == 1);
  if (!stroke.ok() || stroke.value.layer.quads.size() != 1) return;
  const Quad2d& line = stroke.value.layer.quads[0];
  CHECK(line.x == 26.0f && line.width == 254.0f && line.height == 2.0f && line.y == 390.0f);
  CHECK(line.colour.red < 0.5f && line.colour.red > 0.4f && line.texture == kNoTexture);   // 0.94 over 255 / 128: bytes, not the textured reading
}

}  // namespace

void buildHudLayerRefusesWhatDoesNotHoldTogether() {
  const assets::HudArt art = makeArt();   // kind 0 with 300 sprites
  view::HudFacts hud;
  CHECK(buildHudLayer(hud, 14, art).ok());                 // facts of the art's kind lay out
  hud.kind = 1;
  const auto other = buildHudLayer(hud, 14, art);          // another kind than the art's: refused, not drawn from the wrong table
  CHECK(!other.ok() && other.error.find("kind") != std::string::npos);
  hud.kind = 0;
  assets::HudArt shortTable = art;
  shortTable.sprites.resize(speedDigitSprite(0));          // the speed digit is not in the table
  const auto cut = buildHudLayer(hud, 14, shortTable);
  CHECK(!cut.ok() && cut.error.find("speed digit") != std::string::npos);
}

// Every element keeps the original's size and its distance to its anchor edge at any width (hud.md 9.12): left stays, right keeps its distance to the right edge, the centred one its
// distance to the centre, the stretched stroke runs to the same fraction of the width. A 3:4 output builds the 640 layer (a narrower output crops it).
void anchorsKeepTheMargins() {
  const assets::HudArt art = makeArt();
  const std::vector<HudDraw> draws = {draw::Sprite{0xEE, 100, 20, 0, 0, ColourRef{false, 0x80808080u}}, draw::Sprite{0xEE, 500, 20, 0, 0, ColourRef{false, 0x80808080u}},
                                      draw::Sprite{0xEE, 300, 20, 0, 0, ColourRef{false, 0x80808080u}}, draw::Stroke{0, 250, 400, ColourRef{false, 0x80808080u}}};
  const std::vector<Anchor> anchors = {Anchor::Left, Anchor::Right, Anchor::Centre, Anchor::Stretch};
  const auto reference = toLayer2d(draws, anchors, art, view::HudFacts{}, 640.0f);
  CHECK(reference.ok() && reference.value.layer.width == 640.0f && reference.value.layer.quads.size() == 4);
  if (!reference.ok() || reference.value.layer.quads.size() != 4) return;
  for (const float aspect : {16.0f / 9.0f, 21.0f / 9.0f, 16.0f / 10.0f}) {
    const float width = kLayer2dShownRows * aspect;
    const auto wide = toLayer2d(draws, anchors, art, view::HudFacts{}, width);
    CHECK(wide.ok() && wide.value.layer.width == width && wide.value.layer.quads.size() == 4);
    if (!wide.ok() || wide.value.layer.quads.size() != 4) continue;
    // The layer is drawn last to first: quad 3 is the first call.
    const Quad2d &left = wide.value.layer.quads[3], &right = wide.value.layer.quads[2], &centre = wide.value.layer.quads[1], &stroke = wide.value.layer.quads[0];
    const Quad2d &rl = reference.value.layer.quads[3], &rr = reference.value.layer.quads[2], &rc = reference.value.layer.quads[1], &rs = reference.value.layer.quads[0];
    CHECK(left.x == rl.x && left.width == rl.width && left.y == rl.y);                                                               // the left margin is the reference's
    CHECK(std::fabs((width - (right.x + right.width)) - (640.0f - (rr.x + rr.width))) < 1e-3f && right.width == rr.width);        // the right margin is the reference's
    CHECK(std::fabs((centre.x + centre.width * 0.5f - width * 0.5f) - (rc.x + rc.width * 0.5f - 320.0f)) < 1e-3f);               // the centre's offset is the reference's
    CHECK(std::fabs(stroke.x - rs.x * width / 640.0f) < 1e-3f && std::fabs(stroke.width - rs.width * width / 640.0f) < 1e-3f);   // the stretched element grows with the screen
  }
  CHECK(!toLayer2d(draws, anchors, art, view::HudFacts{}, 600.0f).ok());                   // narrower than the original's screen: refused (the producer builds 640)
  CHECK(!toLayer2d(draws, anchors, art, view::HudFacts{}, 5000.0f).ok());                  // wider than the widest layer: refused
  CHECK(!toLayer2d(draws, {Anchor::Left}, art, view::HudFacts{}, 640.0f).ok());            // one anchor a call
  // buildHudLayer: the width is 480 times the aspect, 640 at 4:3 and below.
  assets::HudArt full = makeArt();
  view::HudFacts hud;
  hud.kind = 0;
  full.kind = 0;
  const auto at169 = buildHudLayer(hud, 14, full, 16.0f / 9.0f), at43 = buildHudLayer(hud, 14, full), at34 = buildHudLayer(hud, 14, full, 3.0f / 4.0f);
  CHECK(at169.ok() && std::fabs(at169.value.width - 853.3333f) < 1e-2f);
  CHECK(at43.ok() && at43.value.width == 640.0f && at34.ok() && at34.value.width == 640.0f);
  CHECK(!buildHudLayer(hud, 14, full, 0.0f).ok() && !buildHudLayer(hud, 14, full, std::nanf("")).ok() && !buildHudLayer(hud, 14, full, 10.0f).ok());   // no aspect, a NaN, an absurd one
}

// The text routine's control character 7 toggles the narrow digits (`0x250458`): a glyph is centred in a cell four short of its width, the cursor moves by that cell; outside it by the font's advance.
void theNarrowDigitsToggle() {
  assets::HudArt art = makeArt();
  art.fonts[0].advance.fill(10);   // the made-up name font: 16 x 16 cells, an advance of 10
  art.fonts[0].cellsPerRow = 16;
  const auto layer = toLayer2d({draw::Text{assets::kNameFont, 100, 0, "A\aAB\aC", ColourRef{false, 0x80808080u}}}, art, view::HudFacts{});
  CHECK(layer.ok() && layer.value.layer.quads.size() == 4);
  if (!layer.ok() || layer.value.layer.quads.size() != 4) return;
  const auto& q = layer.value.layer.quads;   // drawn last to first
  CHECK(q[3].x == 100.0f);                          // A: at the cursor, wide
  CHECK(q[2].x == 110.0f + 3.0f);                   // narrow A: centred in 16 against its advance 10
  CHECK(q[1].x == 110.0f + 12.0f + 3.0f);           // narrow B: the cursor moved by 16 - 4
  CHECK(q[0].x == 110.0f + 24.0f);                  // C: wide again, at the cursor
}

// The kinds with a tachometer file have no pointer: the pointer call is one quad of the sweep sprite (0xE1 + the kind's), colour added, alpha test at most the reference of the revs (formats/HUD.md 7).
void aSweepKindDrawsItsSpriteAddedWithTheRevsReference() {
  assets::HudArt art = makeArt();
  art.needle = {};
  assets::HudArtSprite& sweep = art.sprites[0xE1 + 3];   // kind 9's sweep picture: 200 x 120 at the sheet's corner, drawn at (425, 320)
  sweep.x = 425;
  sweep.y = 320;
  sweep.width = 200;
  sweep.height = 120;
  sweep.sheet = sweep.litSheet = 1;
  art.sheets[1].width = 256;
  art.sheets[1].height = 128;
  view::HudFacts hud;
  hud.kind = 9;
  hud.revs = 7000;   // kind 9 at 7000 revs: (7000 - 7000) / 0x56 + 0x54
  const auto layer = toLayer2d({draw::Pointer{0}}, art, hud);
  CHECK(layer.ok() && layer.value.layer.quads.size() == 1 && layer.value.layer.triangles.empty());
  if (!layer.ok() || layer.value.layer.quads.size() != 1) return;
  const Quad2d& q = layer.value.layer.quads[0];
  CHECK(q.blend == Blend2d::AddColour && q.alphaTest == AlphaTest2d::LessEqual && q.alphaRef == 0x54);
  CHECK(q.x == 426.0f && q.y == 321.0f && q.width == 200.0f && q.height == 120.0f && q.v1 == 120.0f / 128.0f);
  // The cell's own range, point sampled (the draw's TEX1 is zero in the oracle's stream): a texel's alpha is the palette's alone, so a tick whose alpha is over the reference is discarded whole, with no mixed
  // alpha at its edge (the dim slivers of the oracle's 597-wide frames are its renderer's area sampling of the 640 -> 597 squeeze; the 640-wide frames have none).
  CHECK(q.u0 == 0.0f && q.u1 == 200.0f / 256.0f && q.v0 == 0.0f);
  CHECK(q.colour.red == 1.0f && q.colour.alpha == 1.0f && q.filter == Filter2d::Point);
  hud.revs = 3500;   // below 7000: 3500 / 0x7D + 0x1B
  const auto lower = toLayer2d({draw::Pointer{0}}, art, hud);
  CHECK(lower.ok() && lower.value.layer.quads.size() == 1 && lower.value.layer.quads[0].alphaRef == 3500 / 0x7D + 0x1B);
  hud.kind = 0;   // a needle kind's pointer is triangles, no sweep quad and no alpha test
  art = makeArt();
  const auto needle = toLayer2d({draw::Pointer{0}}, art, hud);
  CHECK(needle.ok() && needle.value.layer.quads.empty() && !needle.value.layer.triangles.empty());
  hud.kind = 9;
  art.sprites[0xE1 + 3].sheet = -1;   // a sweep sprite with no picture is counted, not drawn
  const auto missing = toLayer2d({draw::Pointer{0}}, art, hud);
  CHECK(missing.ok() && missing.value.layer.quads.empty() && missing.value.skipped.spritesWithoutSheet == 1);
}

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runHudLayerUnit() {
  aSweepKindDrawsItsSpriteAddedWithTheRevsReference();
  theNarrowDigitsToggle();
  anchorsKeepTheMargins();
  theMeshTextPlacesGlyphsAtTheCursor();
  thePosedTextPlacesGlyphsByThePose();
  aDashIsThreeStripsAndTheLightIsOnTop();
  aPanelIsOneTexturedQuad();
  buildHudLayerRefusesWhatDoesNotHoldTogether();
  aMarkerIsATriangleOfTheCarsPlaceOnTheMap();
  theTwoPlayerRaceMovesItsMarkersAndSpritesAndTakesAHalf();
  textIsOneQuadAGlyphAndAStrokeIsALine();
  theFirstCallIsOnTop();
  aLitCarSeesTheLitPicture();
  aSpriteIsOneQuadOfItsSheet();
  immediateColoursDivideBy128AndClamp();
  tableColoursAreDesignedOnes();
  theTableWordsTheHudReadsComeFromTheArtsTable();
  anArtWithoutTheColourTableIsRefused();
  whatIsNotDrawnIsCountedAndABadArtIsRefused();
  thePointerIsTheMeshAsTriangles();
  anEdgeIsExtendedOneNativePixelOutwardWithTheAlphaFallingToZero();
  aQuarterTurnPointsTheArmUpAndSqueezesBeforeTurning();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
