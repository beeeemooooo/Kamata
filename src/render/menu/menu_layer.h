#pragma once
// The menus' frame as a 2D layer (docs/formats/MENU_ART.md, docs/K8_PLAN.md 3.5, U0b): the calls of one tick of a menu screen (`view::MenuCallFrame`, in the order the game made them) become the quads and
// triangles of a `render::Layer2d`, placed for a layer `width` wide. Depends on `view` and the layer's plain data only: the pictures are `TextureId`s and the strings are found by the caller.
//
// The resolution and the grid are the pass's (`render::HudPass`: the layer is drawn into a picture `k * 448` high, quad edges snapped to whole layer pixels, a sprite's texture range its own cell, one box
// resample): this file makes only quads whose texels are whole layer pixels (a sprite's quad is its cell's size over a picture that is the cell) and whole-pixel shifts for the wide screen.
//
// What draws: a sprite (`0x24C0D8`, and `0x24C398` which only narrows the next sprite), a text run (`0x250458`; the shadow routine and the faded one call it, so they add nothing of their own), a fill
// (`0x2599F0`; its rectangle is in `extra`), a gradient line (`0x259920`). Every other primitive draws nothing (colour, gauge and list work, the fades' steps whose fills are their own calls); the ones
// that should draw and are not understood yet (the dot lattice and its scan lines `0x275DB0`, the 3D letters, a direct packet, the draw state) are counted in `MenuLayerStats::notDrawn`, never silently dropped.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "render/frontend/course_card_trail.h"
#include "render/frontend/layer2d.h"
#include "render/frontend/menu_figure_draw.h"
#include "render/menu/menu_anchor.h"
#include "render/menu/menu_figure.h"
#include "render/menu/menu_lattice.h"
#include "render/menu/menu_layer_art.h"
#include "render/menu/menu_text.h"
#include "view/menu_calls.h"

namespace kamata::render::menu {

struct MenuLayerStats {
  std::map<std::uint8_t, std::size_t> notDrawn;   // by primitive: calls of a primitive that should draw something and do not yet (`view::MenuPrimitive`)
  std::size_t unresolvedText = 0;                 // text runs whose string was empty or not found
  std::size_t endingPicturesMissing = 0;          // K8: the staff roll's picture draws (`0x238578`) with an alpha whose section the art lacks (render/menu/menu_ending_layer.h)
  std::size_t endingCardsMissing = 0;             // K8: the title cards', ticker's and glow's draws whose picture the art lacks (render/menu/menu_ending_cards.h)
  std::size_t spritesWithoutPicture = 0;         // sprite calls whose sprite has no picture, or whose index the art does not have
  std::size_t fillsWithoutRectangle = 0;          // fills whose rectangle the frame does not carry (a frame made from a trace that did not hold it)
  std::size_t lettersWithoutPose = 0;             // 3D letters calls whose pose (`extra[0..2]`: x, y, scale) the frame does not carry
  std::size_t trianglesOverCapacity = 0;          // triangles not added because the layer holds `kMaxTriangles2d` (a layer over it is refused whole)
  std::size_t lettersColourPastTable = 0;         // letter corners whose colour word is past the colour table and the words after it the kit carries (view::menu_colour)
  std::size_t shiftedSpritesWithoutStrip = 0;     // sprite calls with a frame shift (`extra[0]`) whose sprite has no strip of cells: not drawn (its own cell is not the picture the game shows)
  std::size_t modePicturesMissing = 0;           // mode band draws with no picture to show (the frame has no picture request, or the host made none for its item and frame): the band is left empty
  std::size_t courseCardStrips = 0;              // K8 U6: strips of the course card's 3D view drawn (`CourseCamera`)
  std::size_t figureTriangles = 0;               // the main menu's silhouette (`Silhouette`): triangles handed to the figure pass
  std::size_t figuresNotDrawn = 0;               // silhouette requests with no posed figure lent (no figure data, or a build without one); one over the capacity counts in `trianglesOverCapacity`
  std::size_t meshesNotDrawn = 0;               // flat model requests with no mesh in the art, a form the menus never use (rotating, 3D) or no scale
  std::size_t posedGlyphsNotDrawn = 0;          // K8 U5: posed glyph requests with no glyph in font 0 or no scale
  std::size_t glyphsOutOfRange = 0;              // characters with no glyph in the font (a code outside the 0x60 the advance table holds)
  // The race-side screens' helper calls (K8 R6, `menu_race_helpers.h`): the ones drawn add pieces; these draw no picture by their nature. A drawing helper the art cannot show, a 3D letter with no request, and a
  // direct packet the builder does not know are in `notDrawn` (by `DirectPacket`).
  std::size_t helpersStateOnly = 0;     // register writes and texture switches (`0x2581B8`, `0x258220`, `0x2583A0`)
  std::size_t helpersNotDrawing = 0;    // helpers that draw nothing at all (sound, music table, generator, animation table, history)
};

struct MenuLayerResult {
  Layer2d layer;
  std::vector<MenuPiece> pieces;   // what each drawing call made and the anchor it got (the 4:3 box in `x0..y1`)
  MenuLayerStats stats;
  MenuFigureDraw figure;           // the main menu's silhouette for this build (empty without a figure drawn); the layer's quad names the figure pass's picture by `kBoundPicture0`
  CourseCardTrail trail;           // K8 U6: the course card's trail for this tick (`drawn` false without a card view); the layer's composites name its buffers by `kBoundPicture0` (A) and `kBoundPicture1` (B)
};

// The width of the layer for an output of the given size: 640 (a 4:3 screen, or narrower: the pass then adds bars), else 480 times the aspect, rounded to a whole pixel, at most `kLayer2dMaxWidth`.
float menuLayerWidth(std::uint32_t outputWidth, std::uint32_t outputHeight);

// The layer of `frame` on a layer `width` wide (at least 640 and whole: `validLayer2dWidth`; anything else is made 640). A call whose primitive draws nothing contributes nothing.
// What a frame's calls cannot carry and the game holds in memory when it draws: the words of the dot lattice (null: it is not drawn, and counted).
// `memory` (null: none) is what the pieces' shifts were at the last tick of the screen: a piece whose rule's anchor changed moves toward it over several ticks and not at once (`MenuAnchorMemory`).
// `courseCardMemo` (null: none) keeps the course card's view between the builds of one tick (the view does not depend on the width).
// `figure` (null: none) is the main menu's silhouette as the host posed it for the frame's `Silhouette` request (menu_figure.h): a frame with the request and no figure counts it in `figuresNotDrawn`.
MenuLayerResult buildMenuLayer(const view::MenuCallFrame& frame, const MenuLayerArt& art, const MenuTextLookup& text, float width, const LatticeWords* lattice = nullptr, const MenuAnchorMemory* memory = nullptr,
                               CourseCardViewMemo* courseCardMemo = nullptr, const MenuFigureShape* figure = nullptr);

// The order `pieces` are drawn in, back to front (indices into `pieces`). [read: K8 playtest 8, docs/status/k8/results-scenes.md 6.2] The menus' 2D calls link their batches into one chain that `0x21F9C0`
// draws last in, first out, and their sprites write no depth that would stop a whole-screen fill (`MenuPiece::coversLaterCalls`: `0x259D98`, `0x21E968`). So a fill lies over every piece after it in the chain
// (`MenuPiece::chain`: the calls in order, a scene request's pieces at the place it was made) and under every piece before it, whatever their depths: the frame's fills cut the chain into bands, the band after the
// last fill drawn first; in a band the fill that closes it goes first, the rest by depth (equal depths: the earlier in the chain on top, so a scene request's piece wins a tie by the place it was made at; at the same place, the piece made first). The round list's fade `0x264BE0` lies under the name and the roll's letters
// made before it and covers the slots made after it; an award page's fade lies under its title, list and information line and covers the box `0x252CC0` after it; the pause's closing fade covers its list and
// turning letters. [inferred: the builder's scene requests (the 3D letters, the class models, the course card, the figure, the intro) link into the same chain at the place they were made] A frame with a piece
// that `stopsScreenFills` (the course card's 3D view: its vertices write depth over the whole screen) is ordered by depth alone, its fills at their own depth, under it (the card's leave fade does not show over
// the map, as the original's frames show).
std::vector<std::size_t> menuDrawOrder(const std::vector<MenuPiece>& pieces);

}  // namespace kamata::render::menu
