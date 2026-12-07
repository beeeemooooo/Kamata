#pragma once
// Contract K2 of K8 (docs/K8_PLAN.md 3.2, 3.4): what a ported menu screen makes in one tick, as plain data. The game's menu screens draw by calling a few dozen shared primitives; a screen's machine
// makes the same calls through the kit, and each call lands here with its arguments, in the order the game makes them. The oracle's menu trace (docs/formats/MENU_TRACE.md) is the same list, so
// comparing the two proves a screen's layout, animation and timing; the layer builder (render/menu) turns this list into the 2D layer, and `menu_walk` compares it with the trace.
//
// Chip coordinates (the game's own, a 640 x 448 screen), the integer arguments as the game's 32-bit words, the float arguments as raw bits. No widget tree, no guest pointer that means something: a string argument is
// a tagged word (`MenuTextRef` below) that the builder resolves (an address in the user's executable, a label the game builds from code immediates, or text the kit formatted into the frame's pool), and a pointer to
// a record (a fill's rectangle) is accompanied by the record's values in `extra`. After this piece the types are only added to.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace kamata::view {

// The game's menu primitives that the oracle logs (kind 'P' of the trace's header: 27 of them, by address), then, from `kMenuUncomparedBase`, the drawing the game does that the trace does not log (the GS state, the packet
// writers). Names are Kamata's, for what the primitive does (docs/behaviour/menus.md 4). The numbers are never used on disc; an enumerator is only ever added at the end of its range. The oracle comparison maps
// a trace address to one of the first range (in `tests/menu`) and skips the second, which the builder still draws.
enum class MenuPrimitive : std::uint8_t {
  ColourFetch,      // 0x258048(id): the colour table's entry, a pure read
  Gauge,            // 0x2583F0(value, maximum, scale + 4 floats)
  Text,             // 0x250458(font, x, y, string, colour ...): one text run
  ColourFade,       // 0x257F00(id, step): lower an entry's alpha
  Sprite,           // 0x24C0D8(sprite, x, y, z, flag, colour): the fourth argument is a depth, the sixth the colour (the tint)
  TextWidth,        // 0x250788(font, string)
  ColourSave,       // 0x257EB0(slot, id)
  ColourRestore,    // 0x257FE0(slot, id)
  GradientLine,     // 0x259920(x0, y0, x1, y1, colour0, colour1, tint)
  TextShadow,       // 0x250720(font, x, y, string, shadow colour, colour)
  TextFaded,        // 0x276A18(font, x, y, colour id, alpha)
  GaugeEased,       // 0x2585D8: the eased form of the gauge
  FadeOutStep,      // 0x259E30: one step of the leaving fade
  LayoutBlock,      // 0x250848(block): the screen's layout and animation block
  Fill,             // 0x2599F0(rect, colour, tint, flag): a filled quad (the fade, the dim)
  Letters3d,        // 0x259420(string, mode): text as models
  FadeInStep,       // 0x259EF0: one step of the entering fade
  SpriteWidth,      // 0x24C398(sprite, x, y, width, colour): a sprite with its width overridden (it calls 0x24C0D8(sprite, x, y, z, flag, colour))
  Unnamed274810,    // 0x274810: logged, meaning not yet read
  Unnamed276920,    // 0x276920: logged, meaning not yet read
  TextId,           // 0x251230: sets the screen's text or picture id
  HintSet,          // 0x2C09A8(set): the button-hint strip's set
  EnterScreen,      // 0x24D388(screen, group, reset): enter or leave a screen
  ListConfirm,      // 0x24D3C0(pad): the decision word, with its cue
  ListCancel,       // 0x24D410(pad): the cancel word, with its cue
  ListNav,          // 0x24D460(count, axis, pad, sound): the list's cursor
  ResourceLoad,     // 0x274120(first entry, count, heap): a screen's load
  InfoLine,         // 0x250F28(text id): the information box's typed line (K8 K5); the glyphs it draws follow as InfoGlyph calls
  InfoGlyph,        // 0x2508A8(glyph, x, y, colour): one 16 by 16 glyph of that line (glyph = the text code minus 0x40; the colour's high byte is the alpha)

  // Not logged by the oracle, so never compared with it; the kit appends them where the game makes the drawing, and the builder needs them (blend and layering state, packets written inline).
  DrawState = 128,  // 0x258080(8 ints): the alpha, test and depth state of what follows
  LinePacket,       // 0x275DB0(x0, y0, x1, y1, colour0, colour1, tint): one gradient line packet
  DirectPacket,     // a packet the screen writes itself; the values in `extra`, the kind in ints[0]
  DotLattice,       // 0x275AA8: the main menu's dot lattice (its parameters in ints and extra)
  LetterGlyph,      // 0x258CD8(model, glyph, mode): one letter of the 3D font at the text pose, as `Letters3d` draws it (K8 U5: the records title's first letter); ints[0] the one-character text, ints[1] the mode, extra the pose
};

inline constexpr int kMenuPrimitiveCount = 29;       // the compared range
inline constexpr std::uint8_t kMenuUncomparedBase = 128;
constexpr bool isOracleLogged(MenuPrimitive primitive) { return static_cast<std::uint8_t>(primitive) < kMenuUncomparedBase; }

// How a string argument is written (bits 31 and 30 are the kind; a plain value below 0x40000000 with bit 31 clear is an address in the user's executable). The game passes strings that live in its
// executable, copies of them on its stack, labels it builds on its stack from immediates in a function's code, and text it formats at run time; the builder needs the text in all four cases.
//   bit31 clear, bit30 clear   Exe: the address of the string in the executable
//   bit31 set,   bit30 clear   a stack copy of the executable's text at the address in the low 30 bits (the trace shows a stack address)
//   bit31 set,   bit30 set     an inline literal: the function's address in bits 0..21, the label's slot in bits 22..29 (the code's immediates, read by the builder's string reader)
//   bit31 clear, bit30 set     runtime text: the offset in the frame's text pool (the kit's formatted text)
namespace text_ref {
constexpr std::uint32_t exe(std::uint32_t address) { return address & 0x3FFFFFFFu; }
constexpr std::uint32_t stackCopy(std::uint32_t address) { return 0x80000000u | (address & 0x3FFFFFFFu); }
constexpr std::uint32_t inlineLiteral(std::uint32_t function, std::uint32_t slot) { return 0xC0000000u | ((slot & 0xFFu) << 22) | (function & 0x3FFFFFu); }
constexpr std::uint32_t runtime(std::uint32_t poolOffset) { return 0x40000000u | (poolOffset & 0x3FFFFFFFu); }
constexpr bool isStackBacked(std::uint32_t word) { return (word & 0x80000000u) != 0; }
// The one word that is not tagged: an address in the game's scratchpad buffer (0x70000000, the opening's typed captions), which the oracle logs as it is. Its bit 30 reads as the runtime kind above, so every reader of a
// text word tests it first: the text is the call's `extra` (`ui/menu/kit/ext/resource_load.h`, `scratchText`).
inline constexpr std::uint32_t kScratchBase = 0x70000000u, kScratchSize = 0x400u;
constexpr bool isScratch(std::uint32_t word) { return word - kScratchBase < kScratchSize; }
}  // namespace text_ref

// How the layer builder places the call's pieces on a screen wider than 4:3 (docs/K8_PLAN.md 3.5). `Default` leaves it to the builder (the cluster rule); a screen writes another value only where the default
// looks wrong.
enum class MenuAnchor : std::uint8_t { Default, Left, Centre, Right, Stretch };

inline constexpr std::size_t kMenuCallInts = 8;     // a0..a3, t0..t3
inline constexpr std::size_t kMenuCallFloats = 4;   // f12..f15
inline constexpr std::size_t kMenuCallStack = 4;    // words from sp
inline constexpr std::size_t kMenuCallExtra = 4;    // kit data the trace cannot hold (see MenuCall::extra)

struct MenuCall {
  MenuPrimitive primitive = MenuPrimitive::ColourFetch;
  MenuAnchor anchor = MenuAnchor::Default;
  std::uint8_t intCount = 0;       // the arguments that mean something, in each array; the rest are zero
  std::uint8_t floatCount = 0;
  std::uint8_t stackCount = 0;
  std::uint16_t index = 0;         // the nth call from this site in this tick, from 0: with the site, the call's stable id
  std::uint32_t site = 0;          // the address the original call returns to (the trace's `ra`): the call site in the game's code, a constant the ported code passes
  std::array<std::uint32_t, kMenuCallInts> ints{};
  std::array<std::uint32_t, kMenuCallFloats> floats{};   // raw bits
  std::array<std::uint32_t, kMenuCallStack> stack{};
  // What the kit adds that the trace cannot hold, for the builder: the values behind a pointer argument (a fill's rectangle x, y, width, height). Hashed and equal like the rest; the oracle comparison
  // leaves it out, because the oracle logs the pointer and not what it points at.
  std::array<std::uint32_t, kMenuCallExtra> extra{};

  friend bool operator==(const MenuCall&, const MenuCall&) = default;
};

// Contract K6 (placeholder): a request for a 3D scene inside the screen (the turntable's car, the engine, the course card, the garage). The fields are filled when the scenes are built; a screen that
// needs one writes it now with the kind and the site only, and the request is compared as data.
struct MenuSceneRequest {
  std::uint16_t kind = 0;
  std::uint32_t site = 0;
  std::uint16_t index = 0;
  std::array<std::uint32_t, 8> words{};
  // The calls the frame held when the request was made (`MenuKit::sceneRequest`): its place in the frame's chain, between call `callsBefore - 1` and call `callsBefore`. The 2D layer orders a piece the request
  // draws against the frame's whole-screen fills by it (render/menu/menu_layer.h, `menuDrawOrder`). A request made by hand (a tool's or a test's frame) leaves 0: before every call, which changes nothing in a
  // frame with no fill.
  std::uint32_t callsBefore = 0;

  friend bool operator==(const MenuSceneRequest&, const MenuSceneRequest&) = default;
};

// One tick of one screen: its calls in the order made, and its scene requests.
struct MenuCallFrame {
  std::vector<MenuCall> calls;
  std::vector<MenuSceneRequest> scenes;
  std::vector<char> textPool;   // the runtime text of the tick's calls (`text_ref::runtime`), each string ended by a zero byte

  void clear() {
    calls.clear();
    scenes.clear();
    textPool.clear();
  }
  friend bool operator==(const MenuCallFrame&, const MenuCallFrame&) = default;
};

// K8 G1: the direct packet of the garage's selection bar, written inline by `0x27C248` (its kind is that function's address): a five-vertex untextured strip from its tip (x, y + 6) through (x + 16, y) and
// (x + 16, y + 13) to the screen's right edge (640, plus the pass's two pixels). `extra`: [0] the tip's x, [1] the top's y (screen pixels, signed), [2] the colour word (the packet's alpha is 0x80), [3] the pass
// (0 the bar, 1 its shadow, both already moved by two pixels a pass).
namespace garage_bar_packet {
inline constexpr std::uint32_t kKind = 0x27C248;
inline constexpr std::size_t kTipX = 0, kY = 1, kColour = 2, kPass = 3;
}  // namespace garage_bar_packet

// K8: the controller page's own sprite packet, the page `0x2BAEF8` writes it inline (at 0x2BAFEC to 0x2BB09C) after the pad's picture and kicks it with `0x21FCE8` (its kind is the page's address): one flat untextured sprite, no blend, the alpha test
// passing, the depth test on, written at z `kDepth`. `extra`: [0] x | y << 16 and [1] width | height << 16 (signed halves, screen pixels), [2] the colour word (alpha 0x80), [3] the z the packet writes.
// Another page's inline packet of the same layout (e.g. D2012's vibration page, 0x2BE72C) gets its own kind, not this one.
namespace page_fill_packet {
inline constexpr std::uint32_t kKind = 0x2BAEF8;
inline constexpr std::size_t kPlace = 0, kSize = 1, kColour = 2, kDepth = 3;
}  // namespace page_fill_packet

// The packet writer `0x258350(n)`: it sends again the file of slot n of the table `0x1E30670` (through the unlogged `0x21F980`). The kit records it as a direct packet of that kind with n in `extra[0]`
// (`MenuKit::directPacket`). The one decoder of the call: the menus' residency (`host::filesSentBy`) and the race-side builder (`render::menu::writerUploadOf`) both read it here.
namespace packet_writer {
inline constexpr std::uint32_t kKind = 0x258350;
inline std::optional<std::uint32_t> slotOf(const MenuCall& c) {
  if (c.primitive != MenuPrimitive::DirectPacket || c.ints[0] != kKind) return std::nullopt;
  return c.extra[0];
}
}  // namespace packet_writer

// The "Now Loading" animation `0x245A88(counter)` drawn by a menu screen (the music player's hand-off, screen 0B state 3, while the race loader works): the trace does not log it, so the kit records it as a direct
// packet of that kind with the counter in `extra[0]`. The host shows the tick as the loading screen's picture (`view::LoadingFrame`) instead of the menus' layer, as the game draws nothing else on such a tick.
namespace loading_draw {
inline constexpr std::uint32_t kKind = 0x245A88;
inline std::optional<std::uint32_t> counterOf(const MenuCall& c) {
  if (c.primitive != MenuPrimitive::DirectPacket || c.ints[0] != kKind) return std::nullopt;
  return c.extra[0];
}
}  // namespace loading_draw

// K8 U6: the course card's set-up packet `0x27DF70` (its kind is that function's address), written by the card's control `0x266490` on its first tick: the display and the two trail buffers (pages 0x118 and
// 0x15E) cleared to black, FRAME_2 left on 0x15E. `extra` unused. The menus' layer builder takes it as the trail's reset.
namespace course_setup_packet {
inline constexpr std::uint32_t kKind = 0x27DF70;
}  // namespace course_setup_packet

// K8 U6: the direct packet of a sprite's cell, written inline by `0x24C208(sprite, x, y, column, row, height, colour)` (its kind is that function's address; the class and round screen's class plate, sprite 0x20):
// the sprite's cell moved `column` widths across and `row` heights down its sheet, drawn at (x, y) plus the sprite's offset, `height` sixty-fourths of its height tall and centred on y. `extra`: [0] the sprite,
// [1] x | y << 16 (signed halves), [2] column | row << 8 | height << 16, [3] the colour word.
namespace sprite_cell_packet {
inline constexpr std::uint32_t kKind = 0x24C208;
inline constexpr std::size_t kSprite = 0, kPlace = 1, kCell = 2, kColour = 3;
constexpr std::uint32_t place(std::int32_t x, std::int32_t y) { return (static_cast<std::uint32_t>(x) & 0xFFFFu) | (static_cast<std::uint32_t>(y) << 16); }
constexpr std::uint32_t cell(std::uint32_t column, std::uint32_t row, std::uint32_t height) { return (column & 0xFFu) | ((row & 0xFFu) << 8) | ((height & 0xFFFFu) << 16); }
}  // namespace sprite_cell_packet

// The value-by-value hash of a frame: the counts, then every call in order (every field of each), then the scene requests. Order matters: two frames with the same calls in another order differ.
std::uint64_t hashMenuCallFrame(const MenuCallFrame& frame);

}  // namespace kamata::view
