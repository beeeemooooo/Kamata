#include "render/hud/hud_layer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <variant>

#include "assets/hud/hud_sweep.h"
#include "core/trig.h"
#include "render/hud/hud_layout.h"
#include "render/hud/hud_mesh_draw.h"
#include "render/hud/hud_posed_mesh.h"
#include "render/hud/hud_shapes.h"
#include "render/hud/needle_angle.h"

namespace kamata::render::hud {
namespace {

constexpr float kGameFull = 128.0f;           // the original's colour channels: 0x80 is 1.0

Rgba rgba(float r, float g, float b, float a = 1.0f) { return {r, g, b, a}; }

// The colour of a reference. An immediate is the original's word (bytes red, green, blue, alpha; 0x80 is full). A table index is the art's table word for the ids `readFromTable` names, else a designed
// colour (ours, hud.md 8): the text is white, the labels yellow, the highlight red, the sign's text green.
Rgba tableColour(std::uint32_t index) {
  switch (index) {
    case 0xEA: return rgba(0.95f, 0.15f, 0.10f);   // the position label and the best lap (red in the original's frame)
    case 0xE8: return rgba(0.94f, 0.70f, 0.0f);    // the labels (yellow in the original's frame: the captions and the sign's rule)
    case 0xE3: return rgba(240.0f / kGameFull, 238.0f / kGameFull, 238.0f / kGameFull);   // the message line (white in the original's frame: the bytes (240, 238, 238) of its untextured vertices)
    case 0xEC: return rgba(0.0f, 0.90f, 0.0f);     // the sign's text (green in the original's frame)
    case 0xEB: return rgba(120.0f / kGameFull, 119.0f / kGameFull, 119.0f / kGameFull);   // the sign's name and the icons' white (ours, designed from the bytes of the owner's frame 11,106)
    case 0xE9: return rgba(0.0f, 24.0f / kGameFull, 122.0f / kGameFull);                  // the icons' blue back (ours, designed from the same bytes)
    case 0xE6: return rgba(1.0f, 0.55f, 0.20f);   // the TIME UP banner's glow (ours, designed: no frame)
    case 0x6D: return rgba(0.0f, 0.0f, 0.0f);                                               // the countdown's shadow layer (the bytes of the oracle's stream: black)
    case 0x6E: return rgba(127.0f / kGameFull, 127.0f / kGameFull, 127.0f / kGameFull);   // its grey layer (the stream's bytes)
    case 0x6F: return rgba(222.0f / kGameFull, 222.0f / kGameFull, 222.0f / kGameFull);   // its light layer (the stream's bytes)
    case 0xE2: return rgba(0.80f, 0.12f, 0.04f);   // the map's marker of the player's car (red in the original's frame)
    default: return rgba(0.95f, 0.95f, 0.95f);     // text
  }
}

// The words the HUD reads from the colour table the art holds (`HudArt::colours`): the map's markers (the leader's 0xD0, the duel's and Battle Royal's rivals 0xD1 to 0xD4), the gain sign's
// four chasers 0xDC to 0xDF and its arrow 0xED, and the two-player race's rules 0xF6. The words above are still designed colours (ours, D113: the others the frames compared are exact to them).
constexpr bool readFromTable(std::uint32_t index) { return (index >= 0xD0 && index <= 0xD4) || (index >= 0xDC && index <= 0xDF) || index == 0xED || index == 0xF6; }

// The original's word as a colour: bytes red, green, blue, alpha, 0x80 is full.
Rgba wordColour(std::uint32_t w) {
  const auto channel = [](std::uint32_t byte) { return std::min(1.0f, static_cast<float>(byte) / kGameFull); };
  return rgba(channel(w & 0xFF), channel((w >> 8) & 0xFF), channel((w >> 16) & 0xFF), channel(w >> 24));
}

// `words` holds the whole table (`toLayer2d` refuses an art that does not) and the ids read from it are bytes, so a missing word cannot reach here.
Rgba resolve(const ColourRef& colour, const std::vector<std::uint32_t>& words) {
  if (!colour.fromTable) return wordColour(colour.value);
  Rgba out = readFromTable(colour.value) ? wordColour(words[colour.value]) : tableColour(colour.value);
  out.alpha *= static_cast<float>(colour.alpha) / kGameFull;
  return out;
}

// The colour of an untextured primitive (a stroke, the glyphs): its bytes, so the table's word over 255, not over 128 (the table's colours are made for the textured case).
Rgba untexturedColour(const ColourRef& colour, const std::vector<std::uint32_t>& words) {
  Rgba out = resolve(colour, words);
  out.red *= kGameFull / 255.0f;
  out.green *= kGameFull / 255.0f;
  out.blue *= kGameFull / 255.0f;
  return out;
}

// In the two-player race a sprite the table places below the first half (`y` over 0xE0) is drawn 0xE0 rows up (`0x252CC0`: `y - 0xDF` where the others take `y + 1`).
constexpr std::int16_t kSecondHalfSpriteY = kPlayerRows;
constexpr std::int32_t kSecondHalfRows = 0xDF;
Quad2d spriteQuad(const draw::Sprite& call, const assets::HudArtSprite& sprite, const assets::HudSheet& sheet, bool twoPlayer, const std::vector<std::uint32_t>& colours) {   // `sheet` is the picture the caller chose for the car's light
  Quad2d quad;
  // A width the caller wrote into the record (`draw::Sprite::width`) is the record's width for the whole call, as the original's 0x252CC0 reads it: the quad, the texels and the cell stride of a column.
  const float w = static_cast<float>(call.width >= 0 ? call.width : sprite.width), h = static_cast<float>(sprite.height);
  const float sheetWidth = static_cast<float>(sheet.width), sheetHeight = static_cast<float>(sheet.height);
  quad.x = static_cast<float>(call.x + sprite.x + 1);
  quad.y = static_cast<float>((twoPlayer && sprite.y > kSecondHalfSpriteY ? call.y - kSecondHalfRows : call.y + 1) + sprite.y);
  quad.width = w;
  quad.height = h;
  // The cell's own rectangle, corner to corner: the original's runs one texel past the far corner (0x252CC0) and the graphics chip finds a pixel's texel at the pixel's corner, but a
  // sampler finds it at the pixel's centre, so exactly the cell's range gives pixel i of w the texel i, and, drawn at a whole multiple k of the screen, the k x k block of pixels
  // i the texel i (a range moved half a texel back reads the neighbouring cell in the first block and the one after it in the last: the seam lines of the owner's 1280 x 960 shots).
  quad.u0 = (static_cast<float>(sprite.u) + w * static_cast<float>(call.column)) / sheetWidth;
  quad.v0 = (static_cast<float>(sprite.v) + h * static_cast<float>(call.row)) / sheetHeight;
  quad.u1 = (static_cast<float>(sprite.u) + w * static_cast<float>(call.column + 1)) / sheetWidth;
  quad.v1 = (static_cast<float>(sprite.v) + h * static_cast<float>(call.row + 1)) / sheetHeight;
  quad.colour = resolve(call.colour, colours);
  quad.blend = Blend2d::Alpha;
  quad.filter = Filter2d::Point;   // the sprites are pixel art cut from a grid: a linear filter bleeds the next cell in (assumed: the original sets its filter state with 0x258080 and 0x2581B8, not decoded)
  return quad;
}

// The panel behind a sign (`0x25B028`): the row's cell drawn at the row's offset and one row above it (the packet's vertex offsets 0x6BF and 0xF1F against a sprite's +1: checked against the frame, edge profiles of the ellipse; the
// stream's 0 to 383 by 342 to 446 was a pixel off each way), its texels one to one (the packet's UV runs from the corner to the corner plus the size), the immediate colour over 128 as a sprite's is.
Quad2d signPanelQuad(const draw::Panel& call, const assets::HudSignPanel& panel, const assets::HudSheet& sheet, const std::vector<std::uint32_t>& colours) {
  Quad2d quad;
  const assets::HudSignPanelRow& row = panel.row;
  quad.x = static_cast<float>(row.x);
  quad.y = static_cast<float>(row.y) - 1.0f;
  quad.width = static_cast<float>(row.width);
  quad.height = static_cast<float>(row.height);
  quad.u0 = static_cast<float>(row.u) / static_cast<float>(sheet.width);
  quad.v0 = static_cast<float>(row.v) / static_cast<float>(sheet.height);
  quad.u1 = static_cast<float>(row.u + row.width) / static_cast<float>(sheet.width);
  quad.v1 = static_cast<float>(row.v + row.height) / static_cast<float>(sheet.height);
  quad.colour = resolve(call.colour, colours);
  quad.texture = hudTextureId(static_cast<std::size_t>(panel.sheet));
  quad.blend = Blend2d::Alpha;
  quad.filter = Filter2d::Point;
  return quad;
}

// The place of a mesh vertex on the screen as the original takes it (`0x2589B8`: the matrix is the turn times the squeeze, so a vertex is squeezed first and then turned): the
// file's sixteenths, y times the vertical factor, turned by the pointer's angle, scaled by the hub's factor and moved to the hub.
Point onScreen(const assets::HudNeedleVertex& v, float cosine, float sine, const assets::HudNeedleHub& hub) {
  const float x = static_cast<float>(v.x), y = static_cast<float>(v.y) * kVerticalFactor;
  const float unit = hub.scale / kSixteenths;
  return {hub.x + (x * cosine - y * sine) * unit, hub.y + (x * sine + y * cosine) * unit};
}

// The pointer: the mesh of the needle file as triangles (formats/HUD.md 5), every vertex placed as the original places it and given the colour of its index: the colour table's word at the vertex's
// index plus the set (`0x258CD8`'s third argument: 0x10 when the car's light is on, else 0), its bytes as the colour of an untextured vertex.
constexpr std::size_t kLitColourSet = 0x10;
void pointer(Layer2d& layer, const assets::HudArt& art, const view::HudFacts& hud) {
  const float angle = needleAngle(art.needle.rule, hud.revs);
  const float cosine = core::gameCos(angle), sine = core::gameSin(angle);
  const std::size_t set = hud.lit ? kLitColourSet : 0;
  const std::size_t first = layer.triangles.size();
  appendStrips(
      layer, art.needle.strips, [&](const assets::HudMeshVertex& v) { return onScreen(v, cosine, sine, art.hub); },
      [&](const assets::HudMeshVertex& vertex) {
        const std::uint32_t word = art.colours[(vertex.colourIndex + set) % art.colours.size()];   // toLayer2d has refused an art without the whole table
        const auto byte = [word](int shift) { return static_cast<float>((word >> shift) & 0xFF) / 255.0f; };
        return rgba(byte(0), byte(8), byte(16), static_cast<float>(word >> 24) / kGameFull);
      });
  appendEdgeFringes(layer, first);   // the pointer's draws set the chip's edge anti-aliasing (the unlit stream's PRIM 0x2CC has bit 7)
}

// The marker's triangle in the car's own plane, as `0x253568` has it: the corners (-6, 5), (6, 5) and (0, -8) (x and z), turned by the car's matrix.
// The two-player race moves the marker down by the player's rows and the map's offset (`0x253568`: `player * 0xE0 + 0x72`).
constexpr std::int32_t kTwoPlayerMapRow = 0x72;
constexpr std::array<std::array<float, 2>, 3> kMarkerCorners = {{{-6.0f, 5.0f}, {6.0f, 5.0f}, {0.0f, -8.0f}}};

// One marker: each corner at the map's row's offset plus the car's place over the map's scale plus the turned corner, cut to a whole pixel as the original's float to integer conversion
// does (`0x2D2C40`, assumed a truncation). The map's top is the course's far z as it runs down the screen.
void marker(Layer2d& layer, const Rgba& colour, const assets::HudMapMarkerRow& row, const view::MapMarkerFacts& car, std::int32_t down) {
  std::array<Point, 3> corners;
  for (std::size_t i = 0; i < corners.size(); ++i) {
    const float cx = kMarkerCorners[i][0], cz = kMarkerCorners[i][1];
    const float turnedX = cx * car.acrossX + cz * car.depthX;
    const float turnedZ = cx * car.acrossZ + cz * car.depthZ;
    corners[i].x = static_cast<float>(row.dx + static_cast<std::int32_t>(car.x / row.scale + turnedX));
    corners[i].y = static_cast<float>(row.dy + static_cast<std::int32_t>(-car.z / row.scale + turnedZ) + down);
  }
  Triangle2d triangle;
  triangle.x0 = corners[0].x; triangle.y0 = corners[0].y;
  triangle.x1 = corners[1].x; triangle.y1 = corners[1].y;
  triangle.x2 = corners[2].x; triangle.y2 = corners[2].y;
  triangle.colour0 = triangle.colour1 = triangle.colour2 = colour;
  triangle.blend = Blend2d::Alpha;
  layer.triangles.push_back(triangle);
}

// A string as the text routine lays it out (`0x250458`): a glyph is the cell of the font's grid for its character (the space is the first), drawn where the previous one's advance left the cursor.
// Characters outside the font's range have no cell and are skipped.
void glyphs(Layer2d& layer, const assets::HudFont& font, const assets::HudSheet& sheet, const draw::Text& call, const std::vector<std::uint32_t>& colours) {
  const float sheetWidth = static_cast<float>(sheet.width), sheetHeight = static_cast<float>(sheet.height);
  const float w = static_cast<float>(font.cellWidth), h = static_cast<float>(font.cellHeight);
  const Rgba colour = resolve(call.colour, colours);
  float cursor = static_cast<float>(call.x);
  bool narrow = false;   // the control character 7 toggles the narrow digits: every glyph centred in a cell four short of its width (`0x250458`)
  for (const char character : call.text) {
    if (character == draw::kNarrowToggle) {
      narrow = !narrow;
      continue;
    }
    const std::int32_t index = static_cast<std::int32_t>(static_cast<unsigned char>(character)) - 0x20;
    if (index < 0 || index >= static_cast<std::int32_t>(assets::kFontCharacters)) continue;
    const std::int32_t column = index % font.cellsPerRow, row = index / font.cellsPerRow;
    const float advance = static_cast<float>(font.advance[static_cast<std::size_t>(index)]);
    Quad2d quad;
    quad.x = narrow ? cursor + (w - advance) * 0.5f : cursor;
    quad.y = static_cast<float>(call.y);
    quad.width = w;
    quad.height = h;
    quad.u0 = static_cast<float>(font.u + column * font.cellWidth) / sheetWidth;
    quad.v0 = static_cast<float>(font.v + row * font.cellHeight) / sheetHeight;
    quad.u1 = quad.u0 + w / sheetWidth;
    quad.v1 = quad.v0 + h / sheetHeight;
    quad.texture = hudTextureId(static_cast<std::size_t>(font.sheet));
    quad.colour = colour;
    quad.blend = Blend2d::Alpha;
    quad.filter = Filter2d::Point;
    layer.quads.push_back(quad);
    cursor += narrow ? w - 4.0f : advance;
  }
}

// The mesh text routine (`0x259420`) for the message line: a glyph is the mesh of its character (the space has none and only advances), drawn as the pointer's is, every vertex the glyph's
// colour, placed at the cursor by the scale, with the y squeezed as the pointer's is. The cursor moves by the sum of the two characters' advances and a constant, times the scale
// (`0x259420`'s immediates 180.0 and 0.03125). The loader has checked the string's characters (`readHudMessage`).
void meshText(Layer2d& layer, const assets::HudMeshFont& font, const draw::MeshText& call, float scale, const Rgba& colour) {
  float cursor = static_cast<float>(call.x);
  const float unit = scale / kSixteenths;
  for (std::size_t i = 0; i < call.text.size(); ++i) {
    const std::size_t index = meshIndex(call.text[i]);
    if (index > 0) {
      appendStrips(
          layer, font.glyphs[index - 1],
          [&](const assets::HudMeshVertex& v) { return Point{cursor + static_cast<float>(v.x) * unit, static_cast<float>(call.y) + static_cast<float>(v.y) * kVerticalFactor * unit}; },
          [&](const assets::HudMeshVertex&) { return colour; });
    }
    if (i + 1 < call.text.size()) cursor += nextCursor(font, call.text[i], call.text[i + 1], scale);
  }
}

// One alternative of the draw list to the layer: a new kind of call stops the build here, until it is either drawn or counted.
struct Convert {
  const assets::HudArt& art;
  const view::HudFacts& hud;
  HudLayer& out;
  std::string error;

  bool twoPlayer() const { return hud.raceMode == core::RaceMode::TwoPlayers; }

  // The quad of a sprite call, appended to the layer and returned for the caller to change (a pointer into the layer's vector: valid until the next push). Null when nothing is drawn: the sprite has no
  // picture (counted) or the call is wrong (`error` says why).
  Quad2d* appendSprite(const draw::Sprite& call) {
    if (call.index < 0 || static_cast<std::size_t>(call.index) >= art.sprites.size()) {
      error = "a sprite call names the sprite " + std::to_string(call.index) + ", outside the table";
      return nullptr;
    }
    const assets::HudArtSprite& sprite = art.sprites[static_cast<std::size_t>(call.index)];
    const std::int32_t picture = hud.lit ? sprite.litSheet : sprite.sheet;   // a lit car sees the panel files in the other order (hud.md 9.3)
    if (picture < 0) {
      ++out.skipped.spritesWithoutSheet;
      return nullptr;
    }
    if (static_cast<std::size_t>(picture) >= art.sheets.size()) {
      error = "the sprite " + std::to_string(call.index) + " names the picture " + std::to_string(picture) + ", which the art does not have";
      return nullptr;
    }
    Quad2d quad = spriteQuad(call, sprite, art.sheets[static_cast<std::size_t>(picture)], twoPlayer(), art.colours);
    quad.texture = hudTextureId(static_cast<std::size_t>(picture));
    out.layer.quads.push_back(quad);
    return &out.layer.quads.back();
  }
  // The kinds with a tachometer file have no pointer: `0x251E78` draws the sweep sprite instead (formats/HUD.md 7), colour added to what lies under it, kept where the palette's alpha is at most the revs' reference.
  void sweep() {
    const auto gauge = assets::hudSweepOf(hud.kind, hud.revs);
    if (!gauge.ok()) {
      error = gauge.error;
      return;
    }
    Quad2d* quad = appendSprite(draw::Sprite{gauge.value.sprite, 0, 0, 0, 0, ColourRef{false, 0x80808080}});
    if (quad == nullptr) return;
    quad->blend = Blend2d::AddColour;
    // The draw's TEX1 is zero (the oracle's GS stream, field 4800: MMAG and MMIN nearest; every other HUD sprite has 0x60), so the texel is the point sample the other sprites' quads have, and the palette's alpha the
    // test reads is the texel's own: a tick beyond the lit arc is discarded whole. (The dim slivers of the oracle's 597 x 448 frames are its renderer's: it takes a point sampled sprite by area over the 640 -> 597
    // squeeze; at the game's own 640 x 448 there are none, checked: tools/study/oracle_gauge_native.sh.)
    quad->alphaTest = AlphaTest2d::LessEqual;
    quad->alphaRef = static_cast<std::uint8_t>(gauge.value.reference & 0xFF);   // the test's AREF is an 8-bit field of the register, so a reference is kept as the register keeps it
  }
  void operator()(const draw::Sprite& call) { appendSprite(call); }
  void operator()(const draw::Pointer&) {
    if (assets::hasSweepGauge(hud.kind)) sweep();
    else pointer(out.layer, art, hud);
  }
  void operator()(const draw::Upload&) { ++out.skipped.uploads; }
  void operator()(const draw::Frame& call) { appendFrame(out.layer, call); }
  void operator()(const draw::Rows& call) { appendRows(out.layer, call, twoPlayer()); }
  void operator()(const draw::Line& call) { appendLine(out.layer, call); }
  void operator()(const draw::Box& call) { appendBox(out.layer, call, twoPlayer()); }
  void operator()(const draw::Panel& call) {
    const assets::HudSignPanel& panel = art.signPanel;
    if (panel.sheet < 0 || static_cast<std::size_t>(panel.sheet) >= art.sheets.size()) {
      error = "a panel call and the art has no picture for the panel behind a sign";
      return;
    }
    out.layer.quads.push_back(signPanelQuad(call, panel, art.sheets[static_cast<std::size_t>(panel.sheet)], art.colours));
  }
  void operator()(const draw::Stroke& call) { appendStroke(out.layer, call, untexturedColour(call.colour, art.colours)); }
  void operator()(const draw::Text& call) {
    const auto font = std::find_if(art.fonts.begin(), art.fonts.end(), [&](const assets::HudFont& f) { return f.id == call.font; });
    if (font == art.fonts.end()) {
      error = "a text call names the font " + std::to_string(call.font) + ", which the art does not have";
      return;
    }
    if (font->sheet < 0 || static_cast<std::size_t>(font->sheet) >= art.sheets.size()) {
      error = "the font " + std::to_string(call.font) + " names a picture the art does not have";
      return;
    }
    glyphs(out.layer, *font, art.sheets[static_cast<std::size_t>(font->sheet)], call, art.colours);
  }
  void operator()(const draw::MeshText& call) {
    if (call.scale < 0 || static_cast<std::size_t>(call.scale) >= art.message.scales.size()) {
      error = "a mesh text call names the scale " + std::to_string(call.scale) + ", which the art does not have";
      return;
    }
    error = meshTextError(call.text, "mesh text");
    if (!error.empty()) return;
    meshText(out.layer, art.meshFont, call, art.message.scales[static_cast<std::size_t>(call.scale)], untexturedColour(call.colour, art.colours));
  }
  void operator()(const draw::PosedText& call) {
    error = meshTextError(call.text, "posed text");
    if (!error.empty()) return;
    appendPosedText(out.layer, art.meshFont, call, untexturedColour(call.colour, art.colours));
  }
  void operator()(const draw::Dash& call) {
    appendDash(out.layer, art.countdown, call, {untexturedColour(call.layers[0], art.colours), untexturedColour(call.layers[1], art.colours), untexturedColour(call.layers[2], art.colours)});
  }
  void operator()(const draw::Map& call) {
    if (call.marker < 0 || static_cast<std::size_t>(call.marker) >= hud.markers.size()) {   // the layout is the only producer of marker indices: one outside the facts' markers is its bug
      error = "a map call names the marker " + std::to_string(call.marker) + ", outside the facts' " + std::to_string(hud.markers.size());
      return;
    }
    if (!hud.markers[static_cast<std::size_t>(call.marker)].shown) {   // a marker with no car
      ++out.skipped.maps;
      return;
    }
    marker(out.layer, resolve(call.colour, art.colours), art.mapMarkers, hud.markers[static_cast<std::size_t>(call.marker)], twoPlayer() ? call.player * kPlayerRows + kTwoPlayerMapRow : 0);
  }
};

}  // namespace

namespace {

// Moves what a call just added (the quads and triangles from the given counts on) to its anchor on a layer of width `width` (hud.md 9.12): left stays, centre moves by half the extra
// width, right by all of it, a stretched element's places and widths grow with the screen.
// (`Stretch` suits unrotated quads only: the message line's strokes.)
void place(Layer2d& layer, std::size_t quadsBefore, std::size_t trianglesBefore, Anchor anchor, float width) {
  if (anchor == Anchor::Left) return;
  const float extra = width - kLayer2dWidth;
  const float stretch = width / kLayer2dWidth;
  const auto at = [&](float x) { return anchor == Anchor::Stretch ? x * stretch : x + (anchor == Anchor::Centre ? extra * 0.5f : extra); };
  for (std::size_t i = quadsBefore; i < layer.quads.size(); ++i) {
    Quad2d& quad = layer.quads[i];
    quad.x = at(quad.x);
    quad.pivotX = at(quad.pivotX);
    if (anchor == Anchor::Stretch) quad.width *= stretch;
  }
  for (std::size_t i = trianglesBefore; i < layer.triangles.size(); ++i) {
    Triangle2d& triangle = layer.triangles[i];
    triangle.x0 = at(triangle.x0);
    triangle.x1 = at(triangle.x1);
    triangle.x2 = at(triangle.x2);
  }
}

}  // namespace

core::Outcome<HudLayer> toLayer2d(const std::vector<HudDraw>& draws, const std::vector<Anchor>& anchors, const assets::HudArt& art, const view::HudFacts& hud, float width) {
  using Result = core::Outcome<HudLayer>;
  if (anchors.size() != draws.size()) return Result::failure("the HUD's draw list has " + std::to_string(draws.size()) + " calls and " + std::to_string(anchors.size()) + " anchors");
  if (!validLayer2dWidth(width)) return Result::failure("the HUD layer's width " + std::to_string(width) + " is outside " + std::to_string(static_cast<int>(kLayer2dWidth)) + " to " + std::to_string(static_cast<int>(kLayer2dMaxWidth)));
  if (art.colours.size() != assets::kHudColourWords) return Result::failure("the art holds " + std::to_string(art.colours.size()) + " colour table words, not " + std::to_string(assets::kHudColourWords));
  HudLayer out;
  out.layer.width = width;
  Convert convert{art, hud, out, {}};
  for (std::size_t i = 0; i < draws.size(); ++i) {
    const std::size_t quads = out.layer.quads.size(), triangles = out.layer.triangles.size();
    std::visit(convert, draws[i]);
    if (!convert.error.empty()) return Result::failure(convert.error);
    place(out.layer, quads, triangles, anchors[i], width);
  }
  // The first thing drawn is on top (ours, measured against Fukami's frame, hud.md 9.2): the place digit's shadow is the second copy and lies behind the first, the bands that the
  // list sends after the glyphs lie behind them, the pointer's cap lies over its arm. Every call appends its quads and triangles in the order the original draws them; the layer is drawn
  // last to first (the triangles, which the layer draws after every quad, the same).
  std::reverse(out.layer.quads.begin(), out.layer.quads.end());
  std::reverse(out.layer.triangles.begin(), out.layer.triangles.end());
  return Result::success(std::move(out));
}

core::Outcome<HudLayer> toLayer2d(const std::vector<HudDraw>& draws, const assets::HudArt& art, const view::HudFacts& hud) {
  return toLayer2d(draws, std::vector<Anchor>(draws.size(), Anchor::Left), art, hud, kLayer2dWidth);
}

// The width of `text` in font `id` (`0x250788`: the sum of the characters' advances); 0 for a font the art does not have.
std::int32_t textWidth(const assets::HudArt& art, std::int32_t id, const std::string& text) {
  const auto font = std::find_if(art.fonts.begin(), art.fonts.end(), [&](const assets::HudFont& f) { return f.id == id; });
  if (font == art.fonts.end()) return 0;
  std::int32_t width = 0;
  for (const char character : text) {
    const std::int32_t index = static_cast<std::int32_t>(static_cast<unsigned char>(character)) - 0x20;
    if (index >= 0 && index < static_cast<std::int32_t>(assets::kFontCharacters)) width += font->advance[static_cast<std::size_t>(index)];
  }
  return width;
}

namespace {

// The layer of one half of the two-player race's screen (K6 M4). The layout is the whole screen's (the player's elements `player * 0xE0` rows down, the original's 640 x 448); a half is drawn into a
// picture of its own, 224 rows for the player's half, so the layer takes the player's half of the screen and doubles it: every position and size twice, the player's rows from 0, so that a space of
// 448 rows is the half's 224 over the target's height as the pass maps it. What the layout drew in the other half lies outside the picture and is not seen.
constexpr float kHalfRows = static_cast<float>(kPlayerRows);
void takeHalf(Layer2d& layer, std::int32_t player) {
  const float up = kHalfRows * static_cast<float>(player);
  for (Quad2d& quad : layer.quads) {
    quad.x *= 2.0f;
    quad.y = (quad.y - up) * 2.0f;
    quad.width *= 2.0f;
    quad.height *= 2.0f;
    quad.pivotX *= 2.0f;
    quad.pivotY = (quad.pivotY - up) * 2.0f;
  }
  for (Triangle2d& triangle : layer.triangles) {
    triangle.x0 *= 2.0f;
    triangle.y0 = (triangle.y0 - up) * 2.0f;
    triangle.x1 *= 2.0f;
    triangle.y1 = (triangle.y1 - up) * 2.0f;
    triangle.x2 *= 2.0f;
    triangle.y2 = (triangle.y2 - up) * 2.0f;
  }
  layer.width = std::min(layer.width * 2.0f, kLayer2dMaxWidth);
}

}  // namespace

core::Outcome<Layer2d> buildHudLayer(const view::HudFacts& hud, std::int32_t carCount, const assets::HudArt& art, float aspect) {
  using Result = core::Outcome<Layer2d>;
  if (hud.kind != art.kind) return Result::failure("the HUD's facts are of kind " + std::to_string(hud.kind) + " and the art is of kind " + std::to_string(art.kind));
  const std::int32_t digit = speedDigitSprite(hud.kind);
  if (digit < 0 || static_cast<std::size_t>(digit) >= art.sprites.size()) return Result::failure("the art has no speed digit (sprite " + std::to_string(digit) + ") for the HUD kind " + std::to_string(hud.kind));
  if (std::none_of(art.fonts.begin(), art.fonts.end(), [](const assets::HudFont& f) { return f.id == assets::kNameFont; })) return Result::failure("the art has no name font for the lap and gain signs");
  const auto layout = layoutHudAnchored(hud, carCount, LayoutArt{.speedDigitWidth = art.sprites[static_cast<std::size_t>(digit)].width, .rankLimit = art.rankLimit, .signs = art.signTexts, .messageText = art.message.text, .timeUpText = art.message.timeUp, .rivalWidth = textWidth(art, assets::kNameFont, art.signTexts.rival), .fade = art.fade, .countdown = art.countdown, .revBands = art.revBands});
  if (!layout.ok()) return Result::failure(layout.error);
  // The layer is as wide as the screen the HUD is for, never narrower than the original's 640 (a narrower screen crops it, as before): an element keeps its size and its margin to its edge.
  if (!(aspect > 0.0f) || !std::isfinite(aspect)) return Result::failure("the output's aspect " + std::to_string(aspect) + " is not a positive number");
  const bool half = hud.raceMode == core::RaceMode::TwoPlayers;   // the picture is one half of the screen: the whole screen is twice as tall for the same width
  const float width = std::max(kLayer2dWidth, kLayer2dShownRows * (half ? aspect * 0.5f : aspect));
  auto layer = toLayer2d(layout.value.draws, layout.value.anchors, art, hud, width);
  if (!layer.ok()) return Result::failure(layer.error);
  if (half) takeHalf(layer.value.layer, hud.player);
  return Result::success(std::move(layer.value.layer));
}

}  // namespace kamata::render::hud
