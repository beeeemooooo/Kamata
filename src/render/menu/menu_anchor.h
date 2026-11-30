#pragma once
// Where a menu's pieces go on a layer wider than the original's 4:3 screen (docs/behaviour/hud.md 9.12, the HUD's rule; docs/K8_PLAN.md 3.5). A piece is what one draw call made (a sprite, a text run, a fill, a line): quads
// and triangles of the layer, laid out for the 640-wide screen. Each piece has an anchor: its call's own, or by default the rule's, decided per cluster of touching pieces: a piece that spans nearly the whole
// screen is `Stretch` (a cover, a fade, a bar), the others are grouped by touching boxes and a group whose centre is within 107 of the screen's centre stays `Centre`, otherwise it keeps its distance to the nearer edge
// (`Left` or `Right`); two pieces side by side whose shifts would reverse (the left one moving further) are made one group, so no two pieces that did not overlap at 4:3 overlap after. A piece with its call's own
// anchor is the screen's responsibility: it is left out of the groups and of that guarantee. Then every piece moves by a whole number of layer pixels (0, half the extra width or all of it), so its texels stay whole pixels; a stretched piece is scaled across the width. Pure.
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "render/frontend/layer2d.h"
#include "view/menu_calls.h"

namespace kamata::render::menu {

// What the layer must give each piece back (the original's 640-wide screen, the centre within this of the screen's centre keeps a cluster centred: hud.md 9.12).
constexpr float kScreenWidth = 640.0f;
constexpr float kCentreBand = 107.0f;
// Pieces this close along a row (pixels of the 640-wide screen) are one group.
constexpr float kJoinGap = 12.0f;
// A piece at least this wide spans the screen (a cover, a fade): it stretches.
constexpr float kStretchWidth = 576.0f;
// A piece this thin (pixels of the 640 by 448 screen) that touches the left or right edge is a gradient line: it stretches like a cover.
constexpr float kThinLine = 4.0f;
// A stretched piece shorter than this is a panel (the information box): what lies inside it is one cluster. A taller one is a cover (a backdrop, a fade) and holds nothing.
constexpr float kPanelHeight = 224.0f;

// A piece's identity from tick to tick of one screen: its call's site, primitive and index (the call's stable id, `MenuCall::index`); a piece no call made (a model) takes `kMenuModelKeyBase` and its order.
inline constexpr std::uint64_t kMenuModelKeyBase = std::uint64_t{1} << 63;
constexpr std::uint64_t menuPieceKey(const view::MenuCall& call) {
  return (static_cast<std::uint64_t>(call.site) << 24) | (static_cast<std::uint64_t>(call.primitive) << 16) | call.index;
}

// `MenuPiece::call` of a piece no call of the chain made.
inline constexpr std::uint32_t kNoMenuCall = ~0u;

struct MenuPiece {
  std::size_t firstQuad = 0, quadCount = 0;
  std::uint64_t key = 0;        // `menuPieceKey` of its call
  float fraction = 0.0f;        // the part of the layer's extra width its shift took (0 Left, 0.5 Centre, 1 Right), set by `applyMenuAnchors`; width-free, so the next tick can start from it; -1 for a stretched piece
  std::size_t firstTriangle = 0, triangleCount = 0;
  view::MenuAnchor anchor = view::MenuAnchor::Default;   // the call's own; `applyMenuAnchors` writes the one it used (never Default)
  std::uint32_t call = 0;       // the index of the call in its frame (for a dump and a test: which call made this piece); `kNoMenuCall` for a piece made after the calls (a model, an intro group, a scene request)
  std::uint32_t chain = 0;       // its place in the frame's chain: 2 i + 1 for a piece of call i, 2 k for a piece of a scene request made after k calls (`view::MenuSceneRequest::callsBefore`); `menuDrawOrder`
  std::uint32_t depth = 0;       // the vertices' depth (the call's Z argument): a piece with a larger depth ends up over one with a smaller, between two fills of the frame (`menuDrawOrder`)
  bool coversLaterCalls = false; // a whole-screen fill (`0x259D98`, `0x21E968`): over every piece after it in the chain, under every piece before it (`menuDrawOrder`)
  bool stopsScreenFills = false; // a whole-screen piece whose vertices write depth (the course card's 3D view): every piece of its frame is ordered by depth alone (`menuDrawOrder`)
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;                  // the piece's box on the 640-wide screen (set by the builder from its quads and triangles)
};

// The x shift of an anchor on a layer `width` wide: 0, half of the extra width rounded down, all of it. (`Stretch` is not a shift.)
float anchorShift(view::MenuAnchor anchor, float width);

// What the pieces' shifts were at the last tick of the screen in front (K8 R4, D1448) [ours]. The rule decides a piece's anchor from its cluster's box, so a piece that slides, or a neighbour that comes and goes, can
// change the anchor in the middle of a screen, and the piece would jump by up to the layer's extra width in one tick. With a memory the piece's shift moves toward its anchor's by at most `kEaseStep` of the extra
// width a tick (a stretch is not eased). A piece the memory does not hold, or one that has moved more than `kSamePieceWithin` since, starts at its anchor's shift. The memory is by fractions of the extra width, so it
// does not depend on the layer's width: it is made once a tick by the owner of the frame's sequence (`host::MenuLayers::observe`), and a build for any width from it gives the tick's decisions.
struct MenuAnchorMemory {
  struct Entry {
    float fraction = 0.0f, x0 = 0.0f, y0 = 0.0f;   // the piece's shift as a fraction, and its box's origin on the 640-wide screen
  };
  std::uint32_t screen = 0;                         // which screen the pieces are of: another screen forgets them
  std::unordered_map<std::uint64_t, Entry> pieces;  // by `MenuPiece::key`
};
// A full travel (Left to Right) takes this many ticks; a piece that moves less than this many 640-screen pixels from one tick to the next is the same piece (the menus' slides move 12 a tick).
inline constexpr float kEaseStep = 1.0f / 24.0f;
inline constexpr float kSamePieceWithin = 64.0f;

// The memory the pieces of one tick leave for the next (`screen` names the screen they are of).
MenuAnchorMemory rememberMenuAnchors(const std::vector<MenuPiece>& pieces, std::uint32_t screen);

// Gives every piece its anchor and moves its quads and triangles. `layer.width` is set by the caller (640 or wider, whole). Anchors are decided on the pieces' boxes as given (4:3), then applied; with a `memory`, a
// piece whose anchor's shift differs from the one it had eases toward it.
void applyMenuAnchors(Layer2d& layer, std::vector<MenuPiece>& pieces, const MenuAnchorMemory* memory = nullptr);

}  // namespace kamata::render::menu
