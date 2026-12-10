#pragma once
// What the race HUD draws, as the calls the original makes to draw it, in its order (docs/behaviour/hud.md 7): the first stage of the layout. `layoutHud` turns the
// HUD record (`view::HudFacts`) into this list; `toLayer2d` turns the list into quads. The list is the comparison with the original: the generated `0x2538F0` and
// `0x2524E0` make these calls with these arguments (V0, `v0_hud_layout`), so a digit split, a glyph offset or a row number that is wrong shows there and not in a picture.
// A call of the original that this program does not draw yet is still in the list (`Map` and `Upload`; the frames, rules, lines and the box are drawn by `hud_shapes.h`), with the arguments the layout holds:
// the second stage counts what it skips. `Text` is the text routine `0x250458` (the first-lap sign; the two-player race's text is K6).
#include <array>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "view/view_facts.h"

namespace kamata::render::hud {

// A colour the original names: a word of its colour table (`0x258048(index)`) or an immediate word. The second stage resolves a table index to the word of the art's colour table
// (`HudArt::colours`, archive entry 510) for the ids it reads, and to a designed colour (ours, hud.md 7) for the rest.
struct ColourRef {
  bool fromTable = false;
  std::uint32_t value = 0;   // the table index, or the immediate word (alpha in the top byte, 0x80 opaque)
  std::uint32_t alpha = 0x80;   // of a TABLE colour only (an immediate word has its own alpha): the sign's fade lowers the table word's alpha (an immediate has its own)
  bool operator==(const ColourRef&) const = default;
};

// A word of the colour table with the alpha a fade has left it (0x80 is its own: nothing taken).
constexpr ColourRef table(std::uint32_t index, std::uint32_t alpha = 0x80) { return {true, index, alpha}; }

// The rows between the two players' HUDs of the two-player race: the second player's elements are drawn this far down the 640 x 448 screen (`param_1 * 0xe0` in `0x2538F0`, `0x2524E0`, `0x217E78`).
constexpr std::int32_t kPlayerRows = 0xE0;

namespace draw {

// The control character of the text routine (`0x250458`) that toggles the narrow digits: the glyphs between two of them are centred in cells four short of their width.
constexpr char kNarrowToggle = 7;

// 0x252CC0(index, x, y, column, row, colour): cell (column, row) of the grid of sprite `index`, offset by (x, y). The original takes the position and the cell as 16-bit shorts (the check against it truncates them the same way).
struct Sprite {
  std::int32_t index = 0, x = 0, y = 0, column = 0, row = 0;
  ColourRef colour;
  std::int32_t width = -1;   // the width the caller wrote into the sprite table's record before the call (the lap sign's arrow: `0x254FC0`), -1 for the table's own; it sets the quad's width and its texels both
  bool operator==(const Sprite&) const = default;
};
// 0x251E78(player): the tachometer pointer at the shown revs (kinds with a needle file).
struct Pointer {
  std::int32_t player = 0;
  bool operator==(const Pointer&) const = default;
};
// 0x21F980(.., file): a prebuilt packet of the common or panel files, sent between the sprites (the panel backgrounds, the backdrop, the race sheet).
struct Upload {
  enum class Source : std::uint8_t { PanelA, PanelB, Backdrop, Race, RaceTwo };   // RaceTwo: the packet at `DAT_01e30af4` the two-player race's text is followed by
  Source source = Source::PanelA;
  bool operator==(const Upload&) const = default;
};
// 0x253228(x, y), 0x252E50(x, y), 0x253080(x, y): the frames and rules of the time panels, drawn with the original's line routine.
struct Frame {
  std::int32_t x = 0, y = 0;
  bool operator==(const Frame&) const = default;
};
struct Rows {
  std::int32_t x = 0, y = 0;
  bool operator==(const Rows&) const = default;
};
struct Line {
  std::int32_t x = 0, y = 0;
  bool operator==(const Line&) const = default;
};
// 0x253410(player): the position box.
struct Box {
  std::int32_t player = 0;
  bool operator==(const Box&) const = default;
};
// 0x253568(player, colour, car): the course map's car marker, one triangle. `marker` is which of `HudFacts::markers` it stands for (the player's car, or the leader's).
struct Map {
  std::int32_t player = 0;
  ColourRef colour;
  std::int32_t marker = view::kPlayerMarker;
  bool operator==(const Map&) const = default;
};

// 0x250458(font, x, y, text, colour): a string of glyph sprites, each a cell of the font's grid, the next one `advance` further (the font's table).
struct Text {
  std::int32_t font = 0;
  std::int32_t x = 0, y = 0;
  std::string text;
  ColourRef colour;
  bool operator==(const Text&) const = default;
};
// 0x259420(string, font 0): a string of glyph meshes (the message line's), each glyph a mesh of triangle strips placed at the cursor, which then moves by the characters' advance. `scale` is the
// index of the scale in `HudMessageArt::scales` (the original's record +0x18); the position is the cursor's start in the 640 x 448 screen.
struct MeshText {
  std::int32_t scale = 0;
  std::int32_t x = 0, y = 0;
  std::string text;
  ColourRef colour;
  bool operator==(const MeshText&) const = default;
};
// 0x259420(string, flags) with a pose, as the start countdown (0x256B88) calls it: the glyph meshes of `MeshText`, each placed by the pose's matrix (the squeeze, the lift of 260 sixteenths, the
// turn about y then x, the scale, then the position) and not a plain scale. `x` and `y` are the pose's position; a `centred` string adds the width routine's minus half of its width to `x` (0x2596B8).
// `slant` is the call's flag 4: a glyph's x less a quarter of its y, in the mesh's own units. The turns are in radians. The cursor moves as `MeshText`'s does.
struct PosedText {
  float scale = 0.0f;
  float x = 0.0f, y = 0.0f;
  float turnX = 0.0f, turnY = 0.0f;
  bool slant = false;
  bool centred = false;
  std::string text;
  ColourRef colour;
  bool operator==(const PosedText&) const = default;
};
// 0x256828(index, radius): dash `index` of the countdown's ring of 25, three strips of four vertices (the shadow, the grey and the light layer, in that order, each a table word's colour).
struct Dash {
  std::int32_t index = 0, radius = 0;
  std::array<ColourRef, 3> layers;
  bool operator==(const Dash&) const = default;
};
// 0x25B1B0(colour): the panel behind a sign, a textured sprite of the art's `signPanel` row (the common file's section 7: a dark rounded shape with a lighter border) tinted by `colour`, an
// immediate word (alpha the fade's, the bytes 0x60).
struct Panel {
  ColourRef colour;
  bool operator==(const Panel&) const = default;
};
// 0x259920(x0, y, x1, y, colour, colour, ...): a thin horizontal line, an untextured primitive (its colour is read as bytes, not over 128).
struct Stroke {
  std::int32_t x = 0, y = 0, length = 0;
  ColourRef colour;
  bool operator==(const Stroke&) const = default;
};

}  // namespace draw

using HudDraw = std::variant<draw::Sprite, draw::Pointer, draw::Upload, draw::Frame, draw::Rows, draw::Line, draw::Box, draw::Map, draw::Text, draw::MeshText, draw::PosedText, draw::Dash, draw::Panel, draw::Stroke>;

// Where an element of the HUD is pinned on a screen wider than the original's (docs/behaviour/hud.md 9.12; Fukami's rule): to the left edge, the right edge, or the centre, keeping its size and its
// distance to that place; `Stretch` is for what spans the whole width (the message line's two lines), which grows with the screen.
enum class Anchor : std::uint8_t { Left, Centre, Right, Stretch };

// The calls in order, each with the anchor of its element. The layout sets the anchor of what follows with `anchor` (the first element is on the left).
class DrawList {
 public:
  void anchor(Anchor a) { current_ = a; }
  void push_back(HudDraw call) {
    calls_.push_back(std::move(call));
    anchors_.push_back(current_);
  }
  std::vector<HudDraw> takeCalls() { return std::move(calls_); }   // the list is finished: its two vectors move out
  std::vector<Anchor> takeAnchors() { return std::move(anchors_); }

 private:
  std::vector<HudDraw> calls_;
  std::vector<Anchor> anchors_;
  Anchor current_ = Anchor::Left;
};

}  // namespace kamata::render::hud
