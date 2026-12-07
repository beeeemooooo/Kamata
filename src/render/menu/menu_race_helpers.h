#pragma once
// The race-side screens' inline packets as layer pieces (K8 R6, docs/status/k8/r6.md 1): the pause draws through helpers of the game that write their GS packet themselves; the kit records each as a
// `DirectPacket` whose `ints[0]` is the helper's address and whose other words are its arguments (`ui/menu/kit/ext/race_helpers.h`). One function per helper makes the quads and triangles that packet draws,
// in 640 x 448 screen pixels, and the depth it writes; the builder (`menu_layer.cpp`) orders and anchors them like any other piece. Plain data in and out.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "render/frontend/layer2d.h"
#include "render/menu/menu_layer_art.h"
#include "view/menu_calls.h"

namespace kamata::render::menu {

// What a direct packet is to the builder.
enum class RaceHelperKind : std::uint8_t {
  Drawing,      // a helper this file draws (`drawRaceHelper`)
  Letter,       // `0x258CD8`, the flat 3D letter: drawn from its scene request (`view::MenuSceneKind::RaceLetter`), which carries the pose the call cannot
  Switch,       // `0x2583A0(n)`: closes the batch drawn since the last switch with the common file's packet n (`racePacketOf`); `0x21F980` (K8 R7) the same with the upload its slot holds; `0x258350(n)` (the music
                // player) with the file of the writer's slot n (`writerUploadOf`); no picture of its own
  StateOnly,    // a register write with no picture (`0x2581B8` the alpha, `0x258220` and `0x258298` the texture filter)
  NotDrawing,   // a helper that draws nothing at all (the sound driver's volumes, the music table, the generator, the animation table, the history and award calls, the leave page's marker)
  Unknown,      // not a helper of the race-side screens (the front end's own packets, a helper not drawn yet such as the box `0x252CC0`)
};
RaceHelperKind raceHelperKind(std::uint32_t address);

// K8 F1 (D1884): a drawing helper the menus' own layers draw, because it needs none of the race side's per-packet art: the level bars `0x25B730`, the oval `0x25A110` and (K8 U6) the screen fill
// `0x259D98` (their call's words alone), and (K8 U6) the box `0x252CC0`, whose title plates the menus' conversion holds too (`MenuLayers::usePlates`). Drawn on any layer, race art or not, so the menus'
// sound page, records page and course card draw them with no frame-wide choice; every other direct packet on a layer without race art stays not drawn (the car select's `0x21E968` fills, recorded with
// their values in `extra`).
bool raceHelperDrawsOnMenuLayer(std::uint32_t address);

// The packet a switch call names (`0x2583A0(n)`); nothing for another call or a packet past the table.
std::optional<std::uint32_t> racePacketOf(const view::MenuCall& call);

// K8 R7: what a batch boundary uploads: a switch `0x2583A0(n)` (n in `ints[1]`, or in `extra[0]` as the hint strip records it) the common packet n; a send `0x21F980` (`ints[1]` the table slot, `extra[0]` the plate or
// course plus one: `kit/ext/race_helpers.h` `send`) the packet, `kRaceUploadPlate | n`, `kRaceUploadCourse | n`, or `kRaceUploadNone` for a slot the art does not know. Nothing for a call that is no boundary.
std::optional<std::uint32_t> raceUploadOf(const view::MenuCall& call);
// Whether the call is a recorded send (`0x21F980`): a frame with one records its sends, and its batches are modelled exactly (r7.md 2).
bool isRaceSend(const view::MenuCall& call);
// K8 music player: what the packet writer `0x258350(n)` uploads on a race-side page (`kRaceUploadWriter | n`); nothing for another call. A boundary of the race-side builder only: the menus' own pages send it
// too, and their pictures follow `MenuLayers`' residency (`filesSentBy`), not batches. The call is read by `view::packet_writer::slotOf`.
std::optional<std::uint32_t> writerUploadOf(const view::MenuCall& call);

// What one packet draws: its quads and triangles and the depth it writes.
struct RaceDraw {
  std::vector<Quad2d> quads;
  std::vector<Triangle2d> triangles;
  std::uint32_t depth = 0;
  view::MenuAnchor anchor = view::MenuAnchor::Default;   // K8 R7: a helper that places itself (the oval: Centre); Default leaves it to the call's
  bool coversLaterCalls = false;   // a whole-screen fill (`0x259D98`, `0x21E968`): over what its frame calls after it, under what it called before (`MenuPiece::coversLaterCalls`)
};

// Draws the helper call `c` (of kind `Drawing`) into `out`. `packet` is the common file's packet uploaded with its batch (the cells' pictures; in an exact frame the batch's upload, `raceUploadOf`), `text` the string a text helper's `extra[0]` names (resolved by the
// caller). False, and nothing added, when the art cannot show it (no picture for the packet, no table, a glyph past the tables).
bool drawRaceHelper(const view::MenuCall& c, const MenuRaceArt& art, std::uint32_t packet, const std::string& text, RaceDraw& out);

// The flat 3D letter of a `RaceLetter` request (`0x2589B8`'s flat draw with the pose: a vertex squeezed, lifted, turned about z, scaled and placed). False for a glyph the art has no mesh for, the 3D form (mode bit 0),
// the rotating layout (low nibble 3) or no scale.
bool drawRaceLetter(const view::MenuSceneRequest& request, const MenuRaceArt& art, RaceDraw& out);

// The untextured strip of a `RaceStrip` request.
bool drawRaceStrip(const view::MenuSceneRequest& request, RaceDraw& out);

// K10: the untextured, alpha-blended triangle of a `RaceTriangle` request (the retire page's arrows), at the packet's depth 0xFFFFFF. False for a triangle of no area.
bool drawRaceTriangle(const view::MenuSceneRequest& request, RaceDraw& out);

}  // namespace kamata::render::menu
