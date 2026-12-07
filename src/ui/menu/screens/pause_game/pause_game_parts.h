#pragma once
// The parts of the pause menu (`0x25CCC0`): what its states share (the game's numbers, the working record of one tick, the items) and the states each of the .cpp files draws and steps: the item list
// (pause_list.cpp), the sound page (pause_sound.cpp), the retire (pause_retire.cpp: the fade, the results of a retire, the RETRY / QUIT GP page and the leave). The dispatcher `stepPauseGame` is pause_game.cpp.
#include <algorithm>
#include <bit>

#include "core/convert.h"
#include "core/race_mode.h"
#include "career/rules/awards.h"
#include "career/rules/history.h"
#include "core/trig.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/word_cast.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/results_history.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/results_dispatch/results_dispatch.h"
#include "ui/menu/kit/ext/prelude.h"
#include "view/menu_scene_kinds.h"

#include "ui/menu/screens/pause_game/pause_game.h"

namespace kamata::ui::menu::pause_game {

using core::RaceMode;
namespace race = kit::ext::race;
namespace u1b = kit::ext::u1b;
namespace runner = kit::ext::runner;

// ---- The game's numbers -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The helpers the oracle logs as kind W or V (a `helpers` line of the walk's rows): each writes its GS packet inline, so the port makes a `race::helper` call with the arguments (docs/status/k8/u2a.md).
inline constexpr std::uint32_t kHelperDrawState = 0x258220, kHelperAlpha = 0x2581B8, kHelperRing = 0x25FFF0, kHelperSprite = 0x25B868, kHelperLine = 0x25B960, kHelperPanel = 0x25B028, kHelperLetter = 0x258CD8;
inline constexpr std::uint32_t kHelperLayer = 0x2583A0, kHelperFade = 0x21E968, kHelperResult = 0x2C2FF8;
inline constexpr std::uint32_t kHelperScroll = 0x25B2F8, kHelperDigits = 0x25B588, kHelperBars = 0x25B730, kHelperTrackIndex = 0x2A5E20, kHelperTrackId = 0x2A5E90, kHelperTrackTitle = 0x2A5FB8, kHelperTrackArtist = 0x2A5F90;
inline constexpr std::uint32_t kHelperRandom = 0x211AA0, kHelperVolume = 0x2993E0, kHelperOutput = 0x2993C8;
// The turning letters' pose constants (gp - 0x7210 to - 0x7204: the scale's start, 4.04, and the degree's size, pi / 180, of each of the two letters).
inline constexpr std::uint32_t kLetterScaleFirst = 0x333460, kLetterTurnFirst = 0x333464, kLetterScaleSecond = 0x333468, kLetterTurnSecond = 0x33346C;

inline constexpr std::uint32_t kItemTable = 0x32BCF0;     // five entries of 0x1C bytes: id (u16), y (s16), label (16 bytes), the label's length (u32)
inline constexpr std::uint32_t kItemStride = 0x1C;
inline constexpr std::uint32_t kDescriptionTable = 0x32BD80;   // two texts of 0x28 bytes (two lines) per item id, 0x50 bytes an item
inline constexpr std::uint32_t kLabelRestart = 0x333E10, kLabelExit = 0x333E18;
inline constexpr std::uint32_t kStackRect = 0x1FFFBD0;    // the rectangle the pause's frame holds for its fills: a stack address of the reference machine, which the trace shows
inline constexpr std::uint32_t kConstantRing = 0x333470, kConstantDots = 0x333474;   // gp - 0x7200 and after: radians per degree
inline constexpr std::size_t kChancesWord = outside_word::kRecordPrefix + (0x1E2D140 - 0x1E2D100) / 4;   // the Grand Prix's chances left (-1: none)

inline constexpr std::uint32_t kInputDelay = 100;   // the counter a press sets back to, and from which the list takes input

// The sound page (0x25BB38): its texts, the description table (two lines of 0x28 bytes, 0x50 bytes a row), the labels and the library's table of tracks (0x14 entries of 0xF8 bytes: the id first).
inline constexpr std::uint32_t kTextSelectTrack = 0x32BAD0, kTextSoundConfig = 0x32BAE0, kTextBgmMute = 0x32BB00, kTextRandomPlay = 0x32BB10, kFormatString = 0x333DB0, kTextButton = 0x333DB8;
inline constexpr std::uint32_t kSoundDescriptions = 0x32BB20, kLabelBgm = 0x333DC0, kLabelSe = 0x333DC8, kLabelVoice = 0x333DD0, kLabelMax = 0x333DD8, kLabelOutput = 0x333DE0, kLabelStereo = 0x333DE8, kLabelMono = 0x333DF0;
inline constexpr std::uint32_t kTrackTable = 0x3126F0, kTrackStride = 0xF8, kTrackTitleBase = 0x3126A0, kTrackArtistBase = 0x312650;
inline constexpr std::uint32_t kGlyphAdvances = 0x309D88;   // the scrolling text's glyph widths (words, by glyph index)

using kit::ext::cast::asInt;
using kit::ext::cast::asWord;

inline int f2i(float v) { return core::softFloatToInt32(v); }

// 0x25A0A0: an angle in degrees brought into -180 to 180.
inline float wrapAngle(float a) {
  while (180.0f < a) a = a - 360.0f;
  while (a < -180.0f) a = a + 360.0f;
  return a;
}

struct Item {
  std::uint32_t id = 0;
  int y = 0;
  std::uint32_t label = 0;   // the executable's address of the label text
  int length = 0;
};

// What one tick of the pause works on: the pool's words, the table of items as the mode changes it, and the inputs.
struct Pause {
  MenuKit& kit;
  std::uint32_t* w;          // the pool: `pause_game::PoolWord`
  std::size_t row = 0;       // the screen's row, handed on to the results handler of a retire
  std::array<Item, 5> items;
  int lastItem = 2;          // iStack_d8: the index of the last selectable item
  int spacing = 0x28;        // iStack_d4: the distance of two items
  int mode = 0;
  int port = 0;
  int result = 1;            // iStack_dc
  race::Animation anim;      // entry 5 of the animation table, kept in the pool (`kAnimation`)

  bool is(core::RaceMode m) const { return mode == core::word(m); }
  std::uint32_t& cursor() { return w[kCursor]; }
  std::uint32_t& counter() { return w[kCounter]; }
  std::uint32_t& state() { return w[kState]; }
  std::uint32_t& timer() { return w[kTimer]; }
  int cur() const { return asInt(w[kCursor]); }
  int count() const { return asInt(w[kCounter]); }
  const MenuPad& pad() const { return kit.pads().pad[static_cast<std::size_t>(port)]; }
  // The chances left are a signed halfword at 0x1E2D140 (the halfword after it, 0x1E2D142, is another flag).
  std::uint32_t chancesWord() { return kit.state().outside[kChancesWord] & 0xFFFFu; }
  void decrementChances() {
    std::uint32_t& w0 = kit.state().outside[kChancesWord];
    w0 = (w0 & 0xFFFF0000u) | ((w0 - 1u) & 0xFFFFu);
  }
};

// The items of the mode (the table at `kItemTable`, changed for the Time Attack and the Free Run).
void readItems(Pause& p);

// The library's table of tracks (the executable's, 0x2A5E20 and its neighbours) and the length of a text of the executable (pause_game.cpp).
std::int32_t trackIndex(MenuKit& kit, Site site, std::int32_t id);
std::int32_t trackId(MenuKit& kit, Site site, std::int32_t index);
std::uint32_t trackText(MenuKit& kit, Site site, std::uint32_t helper, std::uint32_t base, std::int32_t id);
int exeLength(MenuKit& kit, std::uint32_t address);

// The states.
void stateList(Pause& p, std::uint32_t lettersModel);
void stateSound(Pause& p);
void stateRetireFade(Pause& p);
MenuResult stateRetireResults(Pause& p);
MenuResult retireResultsHandler(Pause& p);
void stateRetirePage(Pause& p);
void stateLeave(Pause& p);

}  // namespace kamata::ui::menu::pause_game
