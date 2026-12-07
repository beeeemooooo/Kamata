#pragma once
// The music player's overlay (docs/behaviour/menus/music_player_room.md 3): `0x2A59E8` after its first call (the panel's fade, `stepPanelFade`), drawn from the words the fade left and before the drawing's own steps
// (`stepAfterDrawing`): the bar, the panel's lines (`0x2A50D0`) and arrows (`0x2A5338`), the help (`0x2A5748`), the six boxes of the logo and frame (`0x252CC0`, sprites 0x118 to 0x11D), the curtains (`0x2A4E28`), the
// backdrop's tiles (`0x2A4BB0`), the dim and the closing packet. Pure: the calls go to an interface (`MusicRoomPainter`, one function per primitive the game calls, each with the call's return address), which the kit's
// adapter turns into its calls (music_room_kit_draw.h) and the trace test compares with the oracle's (tests/menu/music_room_trace_test.cpp). Ported from the decompile (Ghidra); the sites are the trace's.
#include <cstdint>
#include <initializer_list>

#include "ui/menu/screens/music_room/music_room_machine.h"

namespace kamata::ui::menu::music_room {

// A text the overlay draws. Every string is the game's (the executable's), named here by how the game makes it.
struct RoomText {
  enum class Kind : std::uint8_t {
    Exe,      // the executable's text at `address`, passed as it is
    Copy,     // the executable's text at `address`, copied onto the stack first (`sprintf` with no argument, `strcpy`)
    Number,   // `sprintf(format = address, value)`
    Quoted,   // `sprintf(format = address, text at value)`
    Inline,   // built on the stack from constants in the code of function `address`, slot `value` (kit/text_ref.h `inlineLabel`)
    Cut,      // the first `length` characters of the text of kind `inner` (`address`, `value` its own)
  };
  Kind kind = Kind::Exe;
  std::uint32_t address = 0;
  std::uint32_t value = 0;
  std::uint8_t length = 0;
  Kind inner = Kind::Exe;
};

// The game's functions the overlay calls, by address. `site` is the call's return address in the game.
class MusicRoomPainter {
 public:
  virtual ~MusicRoomPainter() = default;
  virtual std::uint32_t colour(std::uint32_t site, std::int32_t id) = 0;                                                         // 0x258048: the colour table's entry
  virtual std::int32_t textWidth(std::uint32_t site, std::int32_t font, const RoomText& text) = 0;                                // 0x250788
  virtual void textShadow(std::uint32_t site, std::int32_t font, std::int32_t x, std::int32_t y, const RoomText& text, std::uint32_t shadow, std::uint32_t colour) = 0;   // 0x250720
  virtual void gradientLine(std::uint32_t site, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::uint32_t colour0, std::uint32_t colour1, std::uint32_t tint) = 0;   // 0x259920
  virtual void arrow(std::uint32_t site, std::int32_t x, std::int32_t y, std::int32_t size, std::int32_t direction, std::uint32_t colour) = 0;   // 0x274810
  virtual float gauge(std::uint32_t site, std::int32_t value, std::int32_t maximum, std::int32_t scale) = 0;                       // 0x2583F0
  virtual void fill(std::uint32_t site, std::uint32_t rect, std::uint32_t colour, std::uint32_t tint, std::int32_t flag) = 0;      // 0x2599F0(rect, colour, tint, flag)
  virtual void packet(std::uint32_t site, std::int32_t kind) = 0;                                                                  // 0x258350(kind)
  // The helpers that write their packet inline: 0x258298 (the draw mode), 0x252CC0 (a box), 0x2A5450 (the help's arrow), 0x25B868 (a sign row), 0x2583A0 (the batch's switch).
  virtual void helper(std::uint32_t site, std::uint32_t address, std::initializer_list<std::uint32_t> ints) = 0;
  virtual std::uint32_t exeWord(std::uint32_t address) = 0;                                                                       // a word of the executable's data (the name table)
};

// `0x2A59E8` after `0x2A4D28`: draws nothing unless the overlay is shown (`shown`, 0x33441C).
void drawMusicRoom(const MusicRoom& room, MusicRoomPainter& painter);

}  // namespace kamata::ui::menu::music_room
