#include "ui/menu/screens/pause_game/pause_game.h"

#include <algorithm>
#include <bit>

#include "core/convert.h"
#include "core/race_mode.h"
#include "career/rules/awards.h"
#include "career/rules/history.h"
#include "core/trig.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/results_dispatch/results_dispatch.h"
#include "ui/menu/kit/ext/prelude.h"
#include "view/menu_scene_kinds.h"

namespace kamata::ui::menu {

using core::RaceMode;

namespace race = kit::ext::race;
namespace u1b = kit::ext::u1b;
namespace runner = kit::ext::runner;
using namespace pause_game;

namespace {

// ---- The game's numbers -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The helpers the oracle logs as kind W or V (a `helpers` line of the walk's rows): each writes its GS packet inline, so the port makes a `race::helper` call with the arguments (docs/status/k8/u2a.md).
constexpr std::uint32_t kHelperDrawState = 0x258220, kHelperAlpha = 0x2581B8, kHelperRing = 0x25FFF0, kHelperSprite = 0x25B868, kHelperLine = 0x25B960, kHelperPanel = 0x25B028, kHelperLetter = 0x258CD8;
constexpr std::uint32_t kHelperLayer = 0x2583A0, kHelperFade = 0x21E968, kHelperResult = 0x2C2FF8;
constexpr std::uint32_t kHelperScroll = 0x25B2F8, kHelperDigits = 0x25B588, kHelperBars = 0x25B730, kHelperTrackIndex = 0x2A5E20, kHelperTrackId = 0x2A5E90, kHelperTrackTitle = 0x2A5FB8, kHelperTrackArtist = 0x2A5F90;
constexpr std::uint32_t kHelperRandom = 0x211AA0, kHelperVolume = 0x2993E0, kHelperOutput = 0x2993C8;
// The turning letters' pose constants (gp - 0x7210 to - 0x7204: the scale's start, 4.04, and the degree's size, pi / 180, of each of the two letters).
constexpr std::uint32_t kLetterScaleFirst = 0x333460, kLetterTurnFirst = 0x333464, kLetterScaleSecond = 0x333468, kLetterTurnSecond = 0x33346C;

constexpr std::uint32_t kItemTable = 0x32BCF0;     // five entries of 0x1C bytes: id (u16), y (s16), label (16 bytes), the label's length (u32)
constexpr std::uint32_t kItemStride = 0x1C;
constexpr std::uint32_t kDescriptionTable = 0x32BD80;   // two texts of 0x28 bytes (two lines) per item id, 0x50 bytes an item
constexpr std::uint32_t kLabelRestart = 0x333E10, kLabelExit = 0x333E18;
constexpr std::uint32_t kStackRect = 0x1FFFBD0;    // the rectangle the pause's frame holds for its fills: a stack address of the reference machine, which the trace shows
constexpr std::uint32_t kConstantRing = 0x333470, kConstantDots = 0x333474;   // gp - 0x7200 and after: radians per degree
constexpr std::size_t kChancesWord = outside_word::kRecordPrefix + (0x1E2D140 - 0x1E2D100) / 4;   // the Grand Prix's chances left (-1: none)

constexpr std::uint32_t kInputDelay = 100;   // the counter a press sets back to, and from which the list takes input

// The sound page (0x25BB38): its texts, the description table (two lines of 0x28 bytes, 0x50 bytes a row), the labels and the library's table of tracks (0x14 entries of 0xF8 bytes: the id first).
constexpr std::uint32_t kTextSelectTrack = 0x32BAD0, kTextSoundConfig = 0x32BAE0, kTextBgmMute = 0x32BB00, kTextRandomPlay = 0x32BB10, kFormatString = 0x333DB0, kTextButton = 0x333DB8;
constexpr std::uint32_t kSoundDescriptions = 0x32BB20, kLabelBgm = 0x333DC0, kLabelSe = 0x333DC8, kLabelVoice = 0x333DD0, kLabelMax = 0x333DD8, kLabelOutput = 0x333DE0, kLabelStereo = 0x333DE8, kLabelMono = 0x333DF0;
constexpr std::uint32_t kTrackTable = 0x3126F0, kTrackStride = 0xF8, kTrackTitleBase = 0x3126A0, kTrackArtistBase = 0x312650;
constexpr std::uint32_t kGlyphAdvances = 0x309D88;   // the scrolling text's glyph widths (words, by glyph index)

constexpr std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
constexpr int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

int f2i(float v) { return core::softFloatToInt32(v); }

// 0x25A0A0: an angle in degrees brought into -180 to 180.
float wrapAngle(float a) {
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

void readItems(Pause& p) {
  for (std::uint32_t k = 0; k < 5; ++k) {
    const std::uint32_t at = kItemTable + k * kItemStride;
    p.items[k] = Item{p.kit.exeHalf(at), static_cast<int>(static_cast<std::int16_t>(p.kit.exeHalf(at + 2))), at + 4, asInt(p.kit.exeWord(at + 0x14))};
  }
  if (p.is(RaceMode::TimeAttack)) {   // two more items: restart and exit
    p.lastItem = 3;
    p.spacing = 0x1E;
    p.items[3] = Item{4, 0xE6, kLabelRestart, 7};
    p.items[4] = Item{5, 0x104, kLabelExit, 4};
    p.items[1].y = 0xAA;
    p.items[2].y = 200;
  } else if (p.is(RaceMode::FreeRun)) {   // the last item becomes EXIT
    p.items[3].id = 5;
    p.items[3].label = kLabelExit;
    p.items[3].length = 4;
  }
}

// The text the game formats with `sprintf(0x1E2F550, format)` from the table's strings, then measures and draws centred.
void descriptionLine(Pause& p, std::uint32_t format, Site widthSite, Site colourSite, Site textSite, int y) {
  const std::uint32_t text = u1b::bufferText(p.kit.context().frame, format);
  const int width = p.kit.textWidth(widthSite, 0x11, text);
  const std::uint32_t colour = p.kit.colour(colourSite, 0xEB);
  p.kit.text(textSite, 0x11, 0x140 - width / 2, y, text, colour);
}

// One 3D letter of the selected item's name, drawn as the game does while the name turns: the colour saved, the alpha eased, the letter, the colour restored.
// The pose the game writes into the letters' record `[gp - 0x5640]` before the call is not an argument: the screen hands it to the builder as a `RaceLetter` request (K8 R6, docs/status/k8/r6.md 1): x 310, y 212,
// the scale `S - (n % 60) / 40` and the turn about z `wrap(4 n)` degrees (the constants S and the degree's size at `scaleAddress`, `turnAddress`), the lift 260, and the colour entry 0xE3 after the fade.
void animatedLetter(Pause& p, int elapsed, int index, Site saveSite, Site gaugeSite, Site fadeSite, Site letterSite, Site restoreSite, std::uint32_t lettersModel, std::uint32_t scaleAddress, std::uint32_t turnAddress) {
  constexpr float kPoseX = 310.0f, kPoseY = 212.0f, kLift = 260.0f;
  constexpr std::uint32_t kMode = 0xA300;
  MenuKit& kit = p.kit;
  const Item& item = p.items[static_cast<std::size_t>(p.cur()) + 1];
  const float scale = kit.exeReal(scaleAddress) - static_cast<float>(elapsed % 0x3C) / 40.0f;
  const float turn = wrapAngle(static_cast<float>(elapsed * 4)) * kit.exeReal(turnAddress);
  kit.colourSave(saveSite, 0, 0xE3);
  const float eased = kit.gaugeEased(gaugeSite, elapsed % 0x3C, 10, 10, 0x32, 0x14);
  kit.colourFade(fadeSite, 0xE3, asInt(asWord(f2i(127.0f - eased)) & 0xFF));
  const int character = static_cast<std::int8_t>(kit.exeByte(item.label + static_cast<std::uint32_t>(item.length > 0 ? index % item.length : 0))) - 0x21;
  race::helper(kit, letterSite, kHelperLetter, {lettersModel, asWord(character), kMode});
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::RaceLetter), letterSite,
                     {asWord(character), kMode, std::bit_cast<std::uint32_t>(kPoseX), std::bit_cast<std::uint32_t>(kPoseY), std::bit_cast<std::uint32_t>(scale), kit.state().kit.colours[0xE3],
                      std::bit_cast<std::uint32_t>(turn), std::bit_cast<std::uint32_t>(kLift)});
  kit.colourRestore(restoreSite, 0, 0xE3);
}

std::int32_t trackId(MenuKit& kit, Site site, std::int32_t index);

// The list's backdrop: the opening ring and the two description lines of the selected item.
void drawListHeader(Pause& p, int c) {
  MenuKit& kit = p.kit;
  race::helper(kit, 0x25D118, kHelperAlpha, {0, 1, 0, 1, 0});
  race::helper(kit, 0x25D138, kHelperRing, {asWord(c * -6 + 0x168), 0x74, 4});
  kit.colour(0x260040, 0xEB);   // the ring's own colour fetch (inside 0x25FFF0)
  const int alpha = f2i(kit.gauge(0x25D148, c, 0x3C, 0xA2));
  race::helper(kit, 0x25D168, kHelperAlpha, {0, 1, 2, 1, asWord(alpha + 0x1E)});

  const Item& selected = p.items[static_cast<std::size_t>(p.cur()) + 1];
  if (c > 0x50) {
    const std::uint32_t base = kDescriptionTable + (selected.id - 1) * 0x50;
    descriptionLine(p, base, 0x25D1C8, 0x25D1E0, 0x25D1F8, 0x160);
    descriptionLine(p, base + 0x28, 0x25D234, 0x25D24C, 0x25D264, 0x174);
    race::helper(kit, 0x25D26C, kHelperLayer, {3});
  }
}

// The five rows: a colour word each (the title, the items, the chances line), and the row's sprite once its turn has come.
void drawListRows(Pause& p, int c) {
  MenuKit& kit = p.kit;
  std::array<std::uint32_t, 5> colours{};
  const int itemEnd = p.lastItem + 2;
  int threshold = 0x3C;
  for (int e = 0; e < 5; ++e, threshold += 3) {
    const int ramp = (c - threshold) * 5;
    const std::size_t at = static_cast<std::size_t>(e);
    if (e < 1 || itemEnd <= e) {
      colours[at] = kit.colour(0x25D33C, 0xEB) + asWord((ramp < 0x81 ? ramp : 0x80) * 0x1000000) + 0x80000000u;
    } else {
      const bool isCurrent = p.cur() + 1 == e;
      int a = ramp;
      if (isCurrent ? ramp > 0x80 : ramp > 0x40) a = isCurrent ? 0x80 : 0x40;
      colours[at] = kit.colour(0x25D300, 0xEB) + 0x80000000u + asWord((isCurrent ? a + 0x40 : a) * 0x1000000);
    }
    if (threshold < c) {
      if (itemEnd <= e) {
        if (p.is(RaceMode::GrandPrix)) {
          race::helper(kit, 0x25D3B8, kHelperSprite, {0x1B, 0xFE, asWord(p.items[at].y), colours[at]});
          colours[at] = kit.colour(0x25D3C0, 0xE8) + asWord((ramp < 0x81 ? ramp : 0x80) * 0x1000000) + 0x80000000u;
          race::helper(kit, 0x25D3F4, kHelperSprite, {asWord(static_cast<std::int16_t>(p.chancesWord()) + 0x1C), 0x158, asWord(p.items[at].y), colours[at]});
        }
      } else {   // the title (e = 0) and the items
        race::helper(kit, 0x25D38C, kHelperSprite, {p.items[at].id + 0x15, 0xFE, asWord(p.items[at].y), colours[at]});
      }
    }
  }
}

// The selected name's letters, turning a letter at a time (the first from counter 0x6E, the second from 0x50), and the line under it.
void drawListLetters(Pause& p, int c, std::uint32_t lettersModel) {
  MenuKit& kit = p.kit;
  if (c > 0x6E) animatedLetter(p, c - 0x6E, ((c - 0x6E) / 0x3C) * 2 + 1, 0x25D4CC, 0x25D4F0, 0x25D510, 0x25D560, 0x25D56C, lettersModel, kLetterScaleFirst, kLetterTurnFirst);
  if (c > 0x50) {
    const int v = c - 0x50;
    animatedLetter(p, v, (v / 0x3C) * 2, 0x25D624, 0x25D648, 0x25D668, 0x25D6B4, 0x25D6C0, lettersModel, kLetterScaleSecond, kLetterTurnSecond);
    const int y = p.cur() * p.spacing + 0xBE;
    const std::uint32_t colour = kit.colour(0x25D6D8, 0xF3);
    race::helper(kit, 0x25D6F4, kHelperLine, {0xE6, asWord(y), 0x19A, asWord(y), asWord(v), colour});
  }
}

// The cursor: a ring that opens in the first 60 ticks, then settles at the selected row; three dots turn on it.
void drawListCursor(Pause& p, int c) {
  MenuKit& kit = p.kit;
  const float ringRate = kit.exeReal(kConstantRing);
  if (c < 0x3D) {
    const float angle = wrapAngle(static_cast<float>(c * -6 + 0xB4));
    p.w[kPointerX] = asWord(f2i(core::gameCos(angle * ringRate) * 120.0f) + 0x140);
    p.w[kPointerY] = asWord(0xE0 - f2i(core::gameSin(wrapAngle(static_cast<float>(c * -6 + 0xB4)) * ringRate) * 120.0f));
  } else {
    p.w[kPointerX] += p.w[kPointerX] < 0xF4 ? 1u : 0u;
    const int target = p.cur() * p.spacing + 0xB0;
    const int y = asInt(p.w[kPointerY]);
    if (y < target) p.w[kPointerY] = asWord(y + 2);
    else if (target < y) p.w[kPointerY] = asWord(y - 2);
  }
  const float dotRate = kit.exeReal(kConstantDots);
  const int x = asInt(p.w[kPointerX]), y = asInt(p.w[kPointerY]);
  race::helper(kit, 0x25D7F8, kHelperSprite, {0x20, asWord(x - 8), asWord(y - 8), kit.colour(0x25D7DC, 0xEB)});
  const float angle = static_cast<float>(c * -6 + 0xB4);
  {
    const int dx = f2i(core::gameCos(wrapAngle(angle) * dotRate) * 16.0f);
    const int dy = f2i(core::gameSin(wrapAngle(angle) * dotRate) * 8.0f);
    const int px = x + dx, py = y + dy;
    race::helper(kit, 0x25D880, kHelperSprite, {0x21, asWord(px - 4), asWord(py - 4), kit.colour(0x25D86C, 0xEB)});
    const int mx = x - dx, my = y - dy;
    race::helper(kit, 0x25D900, kHelperSprite, {0x21, asWord(mx - 4), asWord(my - 4), kit.colour(0x25D8EC, 0xEB)});
  }
}

// The list's frame lines and panel once the ring has opened, and the dimming fill.
void drawListFooter(Pause& p, int c) {
  MenuKit& kit = p.kit;
  if (c > 0x3C) {
    const std::uint32_t a = kit.colour(0x25D918, 0xE3), b = kit.colour(0x25D924, 0xE3);
    gradientLine(kit, 0x25D948, 0x104, 0x90, 0x17C, 0x90, a, b, 0xFFFFFF);
    const std::uint32_t a2 = kit.colour(0x25D950, 0xE3), b2 = kit.colour(0x25D95C, 0xE3);
    gradientLine(kit, 0x25D980, 0x104, 0x128, 0x17C, 0x128, a2, b2, 0xFFFFFF);
    race::helper(kit, 0x25D9BC, kHelperPanel, {0, c - 0x3C < 0x21 ? asWord((c - 0x3C) * 0x2000000 + 0x404040) : 0x40404040u}, {1.0f});
  }
  race::helper(kit, 0x25D9C4, kHelperLayer, {4});
  const int dim = f2i(kit.gauge(0x25D9EC, c, 0x3C, 0x40));
  kit.fill(0x25DA0C, kStackRect, 0, 0, 0x280, 0x1C0, asWord(dim << 24), 0xFFFFFF, 1);
}

// The input: after 100 ticks, up and down move the cursor (and wrap), a decision acts on the item.
void stepListInput(Pause& p, int c) {
  MenuKit& kit = p.kit;
  if (c > 100 && p.timer() == 0) {
    const std::uint16_t repeat = p.pad().repeat;
    if ((repeat & kPadUp) != 0) {
      p.cursor() = p.cursor() == 0 ? asWord(p.lastItem) : p.cursor() - 1;
      kit.sound(0x25DA80, SoundFn::Cue, {0, 0xFFFF, 3});
      p.counter() = kInputDelay;
    }
    if ((repeat & kPadDown) != 0) {
      p.cursor() = p.cur() == p.lastItem ? 0 : p.cursor() + 1;
      kit.sound(0x25DAD4, SoundFn::Cue, {0, 0xFFFF, 3});
      p.counter() = kInputDelay;
    }
    const std::uint32_t touch = (kit.state().outside[kOutsideTouch] >> (16 * p.port)) & 0xFFFFu;
    const std::uint32_t id = p.items[static_cast<std::size_t>(p.cur()) + 1].id;
    if ((p.pad().decision != 0 && p.state() == kStateList) || (touch == 1 && id == 1)) {
      switch (id) {
        case 1:
          p.result = 0;
          kit.sound(0x25DBA4, SoundFn::Cue, {1, 0xFFFF, 3});
          p.state() = kStateOpening;
          break;
        case 2:
          kit.sound(0x25DBBC, SoundFn::Cue, {2, 0xFFFF, 3});
          p.state() = kStateSound;
          kit.word(blockIndex(0x1E30864)) = 0;
          kit.word(word::kSelH) = p.w[kMusicChoice] == 0xFFFFFFFFu ? 0u : asWord(trackId(kit, 0x25DBF0, asInt(p.w[kMusicChoice]) + 6) + 1);
          break;
        case 3:
        case 5:
          kit.sound(0x25DC14, SoundFn::Cue, {2, 0xFFFF, 3});
          p.state() = kStateRetireFade;
          p.timer() = asWord(p.count() * 4 - 0xB4);   // the counter as the moves of this tick left it
          p.counter() = 0;
          if (p.is(RaceMode::GrandPrix)) p.decrementChances();
          break;
        case 4:
          kit.sound(0x25DC60, SoundFn::Cue, {2, 0xFFFF, 3});
          p.state() = kStateClosing;
          break;
        default: break;
      }
    }
  }
}

// 0x25CCC0, state 1 (and 0x14 after its fade): the item list.
void stateList(Pause& p, std::uint32_t lettersModel) {
  const int c = p.count();
  drawListHeader(p, c);
  drawListRows(p, c);
  drawListLetters(p, c, lettersModel);
  drawListCursor(p, c);
  drawListFooter(p, c);
  stepListInput(p, c);
  p.counter() += 1;
}

// ---- The library's table of tracks (the executable's, 0x2A5E20 and its neighbours) ---------------------------------------------------------------------------------------------------------------------------------------
// Each is a helper the oracle logs as kind V, so the port makes the helper's call and answers from the table.
std::int32_t trackIndex(MenuKit& kit, Site site, std::int32_t id) {   // 0x2A5E20: the 1-based index of the entry with this id, or -1
  race::helper(kit, site, kHelperTrackIndex, {asWord(id)});
  for (std::int32_t i = 0; i < 0x14; ++i)
    if (asInt(kit.exeWord(kTrackTable + static_cast<std::uint32_t>(i) * kTrackStride)) == id) return i + 1;
  return -1;
}
std::int32_t trackId(MenuKit& kit, Site site, std::int32_t index) {   // 0x2A5E90: the id of the entry (1-based), or -1
  race::helper(kit, site, kHelperTrackId, {asWord(index)});
  return index > 0x14 ? -1 : asInt(kit.exeWord(kTrackTable + static_cast<std::uint32_t>(index - 1) * kTrackStride));
}
std::uint32_t trackText(MenuKit& kit, Site site, std::uint32_t helper, std::uint32_t base, std::int32_t id) {   // 0x2A5FB8 (the title) and 0x2A5F90 (the artist): the text of the entry with this id; 0 beyond the table
  race::helper(kit, site, helper, {asWord(id)});
  const std::int32_t index = trackIndex(kit, helper == kHelperTrackTitle ? 0x2A5FC8 : 0x2A5FA0, id);
  return index > 0x14 ? 0u : static_cast<std::uint32_t>(index) * kTrackStride + base;
}

int exeLength(MenuKit& kit, std::uint32_t address) {   // the length of a text of the executable (0x2D6844 on the buffer the game formatted it into)
  int n = 0;
  while (kit.exeByte(address + static_cast<std::uint32_t>(n)) != 0 && n < 0x100) ++n;
  return n;
}

// 0x25B2F8's own drawing: the text's glyphs scroll from x, a glyph is drawn (its colour fetched, 0xE8) when it is not entirely left of the clip (x 0x7C) and the pen is not beyond the right edge (0x204).
void scrollGlyphs(MenuKit& kit, std::uint32_t text, int x) {
  for (std::uint32_t at = text;; ++at) {
    const std::uint32_t c = kit.exeByte(at);
    if (c == 0) break;
    int glyph;
    if (c == 0x20) {
      glyph = 0;
    } else {
      glyph = static_cast<int>(c) - 0x2F;
      if (static_cast<std::uint8_t>(c - 0x30) > 9) {
        glyph = static_cast<int>(c) - 0x36;
        if (static_cast<std::uint8_t>(c - 0x41) > 0x19) {
          if (c == 0x2E) glyph = 0x3F;
          else if (c == 0x2C) glyph = 0x40;
          else if (c == 0x5B) glyph = 0x41;
          else if (c == 0x5D) glyph = 0x42;
          else glyph = static_cast<int>(c) - 0x3C;
        }
      }
    }
    const int advance = asInt(kit.exeWord(kGlyphAdvances + static_cast<std::uint32_t>(glyph) * 4));
    const bool left = x + advance < 0x7C;
    if (0x204 < x) break;
    if (!left) kit.colour(0x25B488, 0xE8);
    x = x + 3 + advance;
    if (0x204 < x) break;
  }
}

// The record's sound bytes (0x1E2F3F8 and after): the output mode and the three volumes in the game's order of rows (BGM, SE, VOICE).
std::uint8_t& volumeByte(career::Record& record, int row) { return row == 0 ? record.volume_2 : row == 1 ? record.volume_0 : record.volume_1; }

// A line of text centred at x = 0x140, as the game draws a formatted line: width, colour, text.
void centredLine(Pause& p, std::uint32_t text, int font, int y, Site widthSite, Site colourSite, Site textSite, std::uint32_t colourId) {
  const int width = p.kit.textWidth(widthSite, font, text);
  const std::uint32_t colour = p.kit.colour(colourSite, static_cast<int>(colourId));
  p.kit.text(textSite, font, 0x140 - width / 2, y, text, colour);
}

// The sound page's frame: four nested rectangles.
void drawSoundFrame(MenuKit& kit, bool editing, std::uint32_t frameColour) {
  const int bottom = (editing ? 0x70 : 0x55) + 0xA0;
  int top = 0xA0, low = bottom;
  for (int i = 0; i < 3; ++i) {
    gradientLine(kit, 0x25BC38, 0x78, top, 0x208, top, frameColour, frameColour, 0xFFFFFF);
    gradientLine(kit, 0x25BC5C, 0x78, low, 0x208, low, frameColour, frameColour, 0xFFFFFF);
    low -= 1;
    gradientLine(kit, 0x25BC84, i + 0x78, 0xA0, i + 0x78, bottom, frameColour, frameColour, 0xFFFFFF);
    gradientLine(kit, 0x25BCAC, 0x208 - i, 0xA0, 0x208 - i, bottom, frameColour, frameColour, 0xFFFFFF);
    top = i + 0xA1;
  }
}

// The track list's upper half: its lines, the selected track's title, the two texts and the buttons. Gives the page's second colour (the game's uVar3).
std::uint32_t drawTrackPageTop(Pause& p, std::uint32_t frameColour) {
  MenuKit& kit = p.kit;
  const std::uint32_t selH = kit.word(word::kSelH);
  gradientLine(kit, 0x25BCE4, 0x78, 0xB2, 0x208, 0xB2, frameColour, frameColour, 0xFFFFFF);
  gradientLine(kit, 0x25BD0C, 0x78, 0xCF, 0x208, 0xCF, frameColour, frameColour, 0xFFFFFF);
  gradientLine(kit, 0x25BD30, 0xC4, 0xDE, 0x208, 0xDE, frameColour, frameColour, 0xFFFFFF);
  gradientLine(kit, 0x25BD54, 0xC4, 0xCF, 0xC4, 0xF5, frameColour, frameColour, 0xFFFFFF);
  gradientLine(kit, 0x25BD78, 0xC5, 0xCF, 0xC5, 0xF5, frameColour, frameColour, 0xFFFFFF);
  const std::uint32_t colourB = kit.colour(0x25BD80, 0xEB);
  if (asInt(selH) > 1) {
    const std::uint32_t title = trackText(kit, 0x25BDA8, kHelperTrackTitle, kTrackTitleBase, asInt(selH) - 1);
    const std::uint32_t text = u1b::bufferText(kit.context().frame, kFormatString, {u1b::FormatArg::text(exeText(title))});
    if (selH == 3) {
      const int width = kit.textWidth(0x25BDD4, 0x11, text);
      kit.text(0x25BDFC, 0x11, -width / 2 + 0x168, 0xE3, text, colourB);
    } else {
      const int width = kit.textWidth(0x25BE0C, 0x12, text);
      kit.text(0x25BE34, 0x12, -width / 2 + 0x168, 0xE3, text, colourB);
    }
  }
  {
    const std::uint32_t t1 = u1b::bufferText(kit.context().frame, kTextSelectTrack);
    const int w1 = kit.textWidth(0x25BE58, 0x11, t1);
    kit.text(0x25BE7C, 0x11, 0x140 - w1 / 2, 0x160, t1, colourB);
    const std::uint32_t t2 = u1b::bufferText(kit.context().frame, kTextSoundConfig);
    const int w2 = kit.textWidth(0x25BE98, 0x11, t2);
    kit.text(0x25BEBC, 0x11, 0x140 - w2 / 2, 0x174, t2, colourB);
  }
  if (p.pad().mode == 5) {
    kit.text(0x25BF0C, 0x11, 0x159, 0x174, exeText(kTextButton), colourB);
    race::helper(kit, 0x25BF14, kHelperLayer, {3});
  } else {
    race::helper(kit, 0x25BF24, kHelperLayer, {3});
    race::helper(kit, 0x25BF38, kHelperSprite, {0x11, 0x159, 0x172, colourB});
  }
  race::helper(kit, 0x25BF4C, kHelperSprite, {0xC, 200, 0x15E, colourB});
  race::helper(kit, 0x25BF68, kHelperSprite, {0xD, 0x1AC, 0x15E, colourB});
  race::helper(kit, 0x25BF78, kHelperPanel, {6, colourB}, {1.0f});
  race::helper(kit, 0x25BF88, kHelperPanel, {7, colourB}, {1.0f});
  race::helper(kit, 0x25BF98, kHelperPanel, {5, colourB}, {1.0f});
  return colourB;
}

// The track list's lower half: the line under the title (BGM MUTE, RANDOM PLAY or the artist of the selected track, scrolling) and the cursor.
void drawTrackPageScroll(Pause& p, std::uint32_t colourB) {
  MenuKit& kit = p.kit;
  std::uint32_t& selH = kit.word(word::kSelH);
  std::uint32_t& scrollCount = kit.word(blockIndex(0x1E30864));
  career::Record& record = kit.record();
  std::uint32_t lineAddress = 0;
  if (asInt(selH) < 2) {
    lineAddress = selH == 0 ? kTextBgmMute : kTextRandomPlay;
  } else {
    lineAddress = trackText(kit, 0x25BFBC, kHelperTrackArtist, kTrackArtistBase, asInt(selH) - 1);
  }
  const std::uint32_t line = asInt(selH) < 2 ? u1b::bufferText(kit.context().frame, lineAddress) : u1b::bufferText(kit.context().frame, kFormatString, {u1b::FormatArg::text(exeText(lineAddress))});
  const int length = exeLength(kit, lineAddress);
  std::uint32_t& scroll = p.w[kScroll];
  const auto restart = [&]() {
    scroll = asWord(length * -10 + 0x14A);
    if (asInt(scroll) < 0x8C) scroll = 0x8C;
  };
  if (scrollCount == 0) restart();
  scrollCount += 1;
  if ((scrollCount & 3) == 0 && 0x3C < scrollCount) scroll = asWord(asInt(scroll) - 3);
  if (asInt(scroll) < length * -0x13 + 0x8C) scroll = 0x230;
  race::helper(kit, 0x25C0B8, kHelperScroll, {0x1E2F550, scroll}).extra[0] = line;   // the buffer's string, for the builder (K8 R6)
  scrollGlyphs(kit, lineAddress, asInt(scroll));
  if (asInt(selH) > 1) {
    race::helper(kit, 0x25C0D0, kHelperDigits, {asWord(asInt(selH) - 1)});
    kit.colour(0x25B660, 0xEB);
    kit.colour(0x25B660, 0xEB);
  }
  // The cursor: Up goes to RANDOM PLAY, Down to BGM MUTE, Left and Right through the tracks.
  const std::uint16_t pressed = p.pad().pressed;
  if ((pressed & 0x1000) != 0 && selH != 1) {
    kit.sound(0x25C110, SoundFn::Cue, {0, 0xFFFF, 3});
    scroll = asWord(exeLength(kit, lineAddress) * -10 + 0x14A);
    if (asInt(scroll) < 0x8C) scroll = 0x8C;
    selH = 1;
    scrollCount = 0;
  } else if ((pressed & 0x4000) != 0 && selH != 0) {
    kit.sound(0x25C188, SoundFn::Cue, {0, 0xFFFF, 3});
    scroll = asWord(exeLength(kit, lineAddress) * -10 + 0x14A);
    if (asInt(scroll) < 0x8C) scroll = 0x8C;
    selH = 0;
    scrollCount = 0;
  } else if (kit.listNav(0x25C1E0, asInt(record.list_unlock_level) + 2, 1, p.port, 0)) {
    scroll = asWord(exeLength(kit, lineAddress) * -10 + 0x14A);
    if (asInt(scroll) < 0x8C) scroll = 0x8C;
    scrollCount = 0;
  }
  race::helper(kit, 0x25C238, kHelperPanel, {2, colourB}, {1.0f});
  race::helper(kit, 0x25C240, kHelperLayer, {2});
}

// The volume rows (the editing page): the descriptions, the labels, the bars and the knobs.
void drawVolumePage(Pause& p, std::uint32_t frameColour) {
  MenuKit& kit = p.kit;
  career::Record& record = kit.record();
  const std::uint32_t row = kit.word(word::kSelV);
  const std::uint32_t mode = record.sound_output_mode;
  const auto line = [&](std::uint32_t format, int y, Site fmtWidth, Site fmtColour, Site fmtText) {
    centredLine(p, u1b::bufferText(kit.context().frame, format), 0x11, y, fmtWidth, fmtColour, fmtText, 0xEB);
  };
  if (row == 3) {
    line(kSoundDescriptions + mode * 0x50 + 0xF0, 0x160, 0x25C35C, 0x25C374, 0x25C38C);
    line(kSoundDescriptions + mode * 0x50 + 0x118, 0x174, 0x25C3B0, 0x25C3C8, 0x25C3E0);
  } else {
    line(kSoundDescriptions + row * 0x50, 0x160, 0x25C410, 0x25C428, 0x25C440);
    line(kSoundDescriptions + row * 0x50 + 0x28, 0x174, 0x25C464, 0x25C47C, 0x25C494);
  }
  const auto label = [&](Site colourSite, std::uint32_t colourId, Site textSite, int x, int y, std::uint32_t address) {
    kit.text(textSite, 0x12, x, y, exeText(address), kit.colour(colourSite, static_cast<int>(colourId)));
  };
  label(0x25C4B8, row == 0 ? 0xE8 : 0xEB, 0x25C4E4, 0xA0, 0xAC, kLabelBgm);
  label(0x25C504, row == 1 ? 0xE8 : 0xEB, 0x25C520, 0xA0, 0xBE, kLabelSe);
  label(0x25C534, row == 2 ? 0xE8 : 0xEB, 0x25C54C, 0xA0, 0xD0, kLabelVoice);
  kit.text(0x25C568, 0x12, 0x1D0, 0xE2, exeText(kLabelMax), frameColour);
  label(0x25C57C, row == 3 ? 0xE8 : 0xEB, 0x25C594, 0xA0, 0xF6, kLabelOutput);
  label(0x25C5A4, mode == 0 ? 0xEB : 0xE7, 0x25C5BC, 0x110, 0xF6, kLabelStereo);
  label(0x25C5D0, mode == 1 ? 0xEB : 0xE7, 0x25C5E8, 0x176, 0xF6, kLabelMono);
  race::helper(kit, 0x25C5F0, kHelperLayer, {3});
  int y = 0xAC;
  for (int i = 0; i < 3; ++i) {
    const std::uint32_t bar = kit.colour(0x25C61C, static_cast<int>(row == static_cast<std::uint32_t>(i) ? 0xE0 : 0xE3));
    race::helper(kit, 0x25C634, kHelperBars, {asWord(volumeByte(record, i) + 1), asWord(i), bar, 0xF0, 0xAC});
    const std::uint32_t knob = kit.colour(0x25C658, static_cast<int>(row == static_cast<std::uint32_t>(i) ? 0xEB : 0xE7));
    race::helper(kit, 0x25C66C, kHelperSprite, {0x12, 0x88, asWord(y), knob});
    y += 0x12;
  }
  race::helper(kit, 0x25C68C, kHelperSprite, {0x13, 0xF0, 0xE2, frameColour});
  const std::uint32_t a = kit.colour(0x25C694, 0xEB), b = kit.colour(0x25C6A0, 0xEB);
  gradientLine(kit, 0x25C6C4, 0xFC, 0xE8, 0x1B8, 0xE8, a, b, 0xFFFFFF);
  race::helper(kit, 0x25C6D8, kHelperSprite, {0x14, 0x1B8, 0xE4, frameColour});
  race::helper(kit, 0x25C6E0, kHelperLayer, {2});
}

// 0x25BB38(editing): the sound page. Its frame (four nested rectangles), then the track list (editing = 0) or the volume rows (editing = 1), then its tail packet.
void drawSoundPage(Pause& p) {
  MenuKit& kit = p.kit;
  const bool editing = p.w[kEditing] != 0;
  const std::uint32_t frameColour = kit.colour(0x25BBF4, 0xE3);
  drawSoundFrame(kit, editing, frameColour);
  if (!editing) {
    drawTrackPageScroll(p, drawTrackPageTop(p, frameColour));
  } else {
    drawVolumePage(p, frameColour);
  }
  const std::uint32_t panelColour = kit.colour(0x25C718, 0xE9);   // the tail packet's colour (its quads are written inline)
  kit.directPacket(0x25C718, 0x8004, {});
  // The panel that packet draws (a strip from (121, 163) to (520, 245), or to 272 while editing), for the builder (K8 R6): the trace holds no value of it.
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::RaceStrip), 0x25C718, {0x79, 0xA3, 0x208, editing ? 0x110u : 0xF5u, panelColour});
}

// 0x25CCC0, state 10: the sound page. Browsing the tracks (editing = 0) or editing the volumes (editing = 1).
void stateSound(Pause& p) {
  MenuKit& kit = p.kit;
  std::uint32_t& selH = kit.word(word::kSelH);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& scrollCount = kit.word(blockIndex(0x1E30864));
  career::Record& record = kit.record();
  const std::uint16_t pressed = p.pad().pressed;
  bool edit = p.w[kEditing] != 0;
  if (!edit) {
    const bool enter = p.pad().mode != 5 ? (pressed & 0x80) != 0 : (pressed & 0x10) != 0;
    if (enter) {
      kit.sound(0x25F3FC, SoundFn::Cue, {0xB, 0xFFFF, 3});
      p.w[kEditing] = 1;
      kit.word(word::kReturnFlag) = selH;
      selV = 0;
      p.w[kSavedBytes] = static_cast<std::uint32_t>(record.volume_2) | (static_cast<std::uint32_t>(record.volume_0) << 8) | (static_cast<std::uint32_t>(record.volume_1) << 16) | (static_cast<std::uint32_t>(record.sound_output_mode) << 24);
      edit = true;
    }
  }
  if (!edit) {
    if (kit.listCancel(0x25F478, p.port) == 0) {
      if (kit.listConfirm(0x25F490, p.port) != 0) {
        p.state() = kStateList;
        if (selH == 0) {
          p.w[kMusicChoice] = 0xFFFFFFFFu;
        } else {
          std::int32_t index;
          if (selH == 1) {
            const std::uint32_t draw = kit::ext::runner::gameRandom(kit, 0x25F4CC);
            race::helper(kit, 0x25F4CC, kHelperRandom, {});
            index = trackIndex(kit, 0x25F4EC, asInt((draw % std::max<std::uint32_t>(record.list_unlock_level, 1)) + 1));
          } else {
            index = trackIndex(kit, 0x25F4FC, asInt(selH) - 1);
          }
          p.w[kMusicChoice] = asWord(index - 6);
        }
        scrollCount = 0;
      }
    } else {
      p.state() = kStateList;
    }
  } else {
    kit.listNav(0x25F538, 4, 0, p.port, 0);
    if (selV < 3) {
      std::uint8_t& volume = volumeByte(record, static_cast<int>(selV));
      selH = volume;
      if (kit.listNav(0x25F580, 0xF, 3, p.port, 10)) volume = static_cast<std::uint8_t>(selH);
    } else {
      selH = record.sound_output_mode;
      if (kit.listNav(0x25F5C4, 2, 1, p.port, 10)) record.sound_output_mode = static_cast<std::uint8_t>(selH);
    }
    if (kit.listCancel(0x25F5E0, p.port) != 0) {
      const std::uint32_t saved = p.w[kSavedBytes];
      record.volume_2 = static_cast<std::uint8_t>(saved);
      record.volume_0 = static_cast<std::uint8_t>(saved >> 8);
      record.volume_1 = static_cast<std::uint8_t>(saved >> 16);
      record.sound_output_mode = static_cast<std::uint8_t>(saved >> 24);
      selH = kit.word(word::kReturnFlag);
      scrollCount = 0;
      p.w[kEditing] = 0;
    }
    if (kit.listConfirm(0x25F644, p.port) != 0) {
      race::helper(kit, 0x25F660, kHelperVolume, {0, asWord(record.volume_0 + 1)});
      race::helper(kit, 0x25F674, kHelperVolume, {1, asWord(record.volume_1 + 1)});
      race::helper(kit, 0x25F688, kHelperVolume, {2, asWord(record.volume_2 + 1)});
      race::helper(kit, 0x25F698, kHelperOutput, {asWord(1 - record.sound_output_mode)});
      p.w[kEditing] = 0;
      scrollCount = 0;
      selH = kit.word(word::kReturnFlag);
    }
  }
  drawSoundPage(p);
  race::helper(kit, 0x25F6CC, kHelperRing, {0xFFFFFE0Cu, 0x74, 4});
  kit.colour(0x260040, 0xEB);
  race::helper(kit, 0x25F6E0, kHelperPanel, {0, 0x60400000}, {1.0f});
  race::helper(kit, 0x25F6F8, kHelperAlpha, {0, 1, 0, 1, 0});
  kit.fill(0x25F74C, kStackRect, 0, 0, 0x280, 0x1C0, 0x40000000, 0xFFFFFF, 1);
}

// A fade of one colour entry by a gauge: save, fade by the byte of 127 minus the gauge (or the gauge itself), the caller draws, restore.
std::uint32_t byteOf(int v) { return asWord(v) & 0xFF; }

constexpr std::uint32_t kHelperRetireResult = 0x29A370;   // the result helper a retire's end calls
constexpr int kRetireFadeEnd = 0xB5;                      // the counter from which a retire that still works ends with result 9

void retireTimeout(Pause& p) {
  if (p.count() >= kRetireFadeEnd && p.result == 1) p.result = 9;
}

// 0x25CCC0, state 2 (the modes other than 3 and 6): the retire confirmation's fade: the list fades out, the page's rules and the dim close in. 160 ticks, then state 3.
void stateRetireFade(Pause& p) {
  MenuKit& kit = p.kit;
  const int c = p.count();
  kit.colourSave(0x25DCE8, 0, 0xEB);
  kit.colourFade(0x25DD10, 0xEB, asInt(byteOf(f2i(kit.gauge(0x25DCF8, c, 0x1E, 0x7F)))));
  p.timer() += 1;
  p.w[kPointerX] = 0xF4;
  const int target = p.cur() * p.spacing + 0xB0;
  const int py = asInt(p.w[kPointerY]);
  if (py < target) p.w[kPointerY] = asWord(py + 2);
  else if (target < py) p.w[kPointerY] = asWord(py - 2);
  const int x = asInt(p.w[kPointerX]), y = asInt(p.w[kPointerY]);
  race::helper(kit, 0x25DD88, kHelperSprite, {0x20, 0xEC, asWord(y - 8), kit.colour(0x25DD70, 0xEB)});
  const float dotRate = kit.exeReal(0x333478);
  const float angle = static_cast<float>(c * -6 + 0xB4);
  const int dx = f2i(core::gameCos(wrapAngle(angle) * dotRate) * 16.0f);
  const int dy = f2i(core::gameSin(wrapAngle(angle) * dotRate) * 8.0f);
  race::helper(kit, 0x25DE34, kHelperSprite, {0x21, asWord(x + dx - 4), asWord(y + dy - 4), kit.colour(0x25DE20, 0xEB)});
  race::helper(kit, 0x25DEB4, kHelperSprite, {0x21, asWord(x - dx - 4), asWord(y - dy - 4), kit.colour(0x25DEA0, 0xEB)});
  kit.colourRestore(0x25DEC0, 0, 0xEB);
  race::helper(kit, 0x25DEC8, kHelperLayer, {4});

  kit.colourSave(0x25DED4, 0, 0xEB);
  kit.colourFade(0x25DF00, 0xEB, asInt(byteOf(f2i(127.0f - kit.gauge(0x25DEE8, c - 0x3C, 0x28, 0x7F)))));
  const std::uint32_t result = exeText(0x333E20);
  const int width = kit.textWidth(0x25DF14, 5, result);
  kit.text(0x25DF48, 0x11, 0x140 - width / 2, 0xA8, result, kit.colour(0x25DF30, 0xEB));
  kit.colourRestore(0x25DF54, 0, 0xEB);

  kit.colourSave(0x25DF84, 0, 0xE3);
  kit.colourFade(0x25DFB0, 0xE3, asInt(byteOf(f2i(127.0f - kit.gauge(0x25DF98, c - 0x50, 0x3C, 0x7F)))));
  const int lineEnd = f2i(kit.gauge(0x25DFC4, c - 0x3C, 100, 400));
  const std::uint32_t a = kit.colour(0x25DFD8, 0xE3), b = kit.colour(0x25DFE4, 0xE3);
  gradientLine(kit, 0x25E008, 0x78, 0xCA, lineEnd + 0x78, 0xCA, a, b, 0xFFFFFF);
  kit.colourRestore(0x25E014, 0, 0xE3);

  const int bars = f2i(kit.gauge(0x25E024, c, 0x3C, 0x80));
  const int topHeight = f2i(kit.gauge(0x25E04C, c, 0x78, 0xA4));
  kit.fill(0x25E070, kStackRect, 0, 0, 0x280, topHeight, asWord(bars << 24), 0xFFFFFF, 0);
  const int lowHeight = f2i(kit.gauge(0x25E08C, c, 0x78, -0xA4));
  kit.fill(0x25E0B0, kStackRect, 0, 0x1C0, 0x280, lowHeight, asWord(bars << 24), 0xFFFFFF, 0);
  const int wash = f2i(kit.gauge(0x25E0D0, c, 0xB4, 0x80)), wash2 = f2i(kit.gauge(0x25E0E4, c, 0xB4, 0x20));
  kit.fill(0x25E118, kStackRect, 0, 0, 0x280, 0x1C0, asWord(wash * 0x1000000 + wash2 * 0x10000), 0xFFFFFF, 1);
  if (c < 0xA0) {
    const float f = kit.gauge(0x25E13C, c - 0x23, 0x7D, 0x50);
    race::helper(kit, 0x25E174, kHelperRing, {0xFFFFFE98u, asWord(f2i((1.0f - f / 100.0f) * 116.0f)), 4});
    kit.colour(0x260040, 0xEB);
    const int ringAlpha = f2i(kit.gauge(0x25E184, c, 0x14, 0x3F));
    race::helper(kit, 0x25E1A4, kHelperAlpha, {0, 1, 2, 1, asWord(ringAlpha + 0xC0)});
    const float f2 = kit.gauge(0x25E1B8, c - 0x23, 0x7D, 0x50);
    const int panelAlpha = f2i(kit.gauge(0x25E1D8, c, 0x14, 0x40));
    race::helper(kit, 0x25E204, kHelperPanel, {0, asWord(panelAlpha * 0x1010101 + 0x40404040)}, {1.0f - f2 / 100.0f});
  }
  const float dim = kit.gauge(0x25E240, c, 0x3C, 0x40);
  const float dim2 = kit.gauge(0x25E254, c, 0x3C, 0x20);
  kit.fill(0x25E290, kStackRect, 0, 0, 0x280, 0x1C0, asWord(f2i(dim + 64.0f) * 0x1000000 + f2i(dim2) * 0x10000), 0xFFFFFF, 1);
  if (c == 0xA0) {
    p.cursor() = 0;
    p.timer() = 0x1E;
    p.counter() = 0;
    race::helper(kit, 0x25E2B4, 0x2C2B58, {});   // 0x2C2B58: the lap list's animation starts (entry 5: 0x2B6678 then 0x2B6720)
    race::animationStart(kit, 0x2C2B78, 5, p.anim, 0, 0, 900, 1);
    race::animationRestart(kit, 0x25E2B4, 5, p.anim);
    p.state() += 1;
  }
  p.counter() += 1;
  retireTimeout(p);
}

// The end of a retire's results handler (state 2 and state 3): its result (an Exit's code; 1 while it works). Any other value ends the retire: the state goes back to 0 and the result helper 0x29A370 runs.
void endRetireWith(Pause& p, const MenuResult& handled, std::uint32_t site) {
  p.result = handled.kind == MenuResultKind::Exit ? asInt(handled.code) : 1;
  if (p.result != 1) {
    p.state() = kStateOpening;
    race::helper(p.kit, site, kHelperRetireResult, {});
  }
}

// 0x25CCC0, state 2 for the modes 3 and 6: no fade of its own, the mode's results handler (0x270910, 0x273C98) runs in its place, the counter climbing by 4 a tick. An unported handler is passed on.
MenuResult stateRetireResults(Pause& p) {
  const MenuResult handled = stepResultsOfMode(p.kit, p.row, asWord(p.mode));
  if (handled.kind == MenuResultKind::Unported) return handled;
  endRetireWith(p, handled, 0x25DCD4);
  p.counter() += 4;
  retireTimeout(p);
  return MenuResult{};
}

// ---- State 3 (the RETRY / QUIT GP page) and state 4 (the leave): walk W8's ticks 4911 to 5600 ---------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kHelperBox = 0x252CC0, kHelperHistory = 0x28B990, kHelperAward = 0x251240;
constexpr std::uint32_t kRetireDelay = 1000, kRetireDecision = 0x424;   // the page takes input until counter 1000; the decision acts at counter 0x424
constexpr std::uint32_t kLeaveWords = 18;   // the stack table of the 3D arrows at the page's lower right (`0x32BF10`, 16 words, two more the frame holds)

// The chances left, as the page reads it (-1: the Grand Prix is over).
int chancesLeft(Pause& p) { return static_cast<std::int16_t>(p.chancesWord()); }

// The line of the table of class names (0x305558) the page shows for the mode: the Grand Prix's class, the duel's opponent after six lines, the Time Attack's class after eleven, then one line a mode.
int retireClassLine(Pause& p) {
  const auto half = [&](std::uint32_t address) { return static_cast<std::int16_t>(kit::ext::runner::prefixHalf(p.kit, address)); };
  switch (core::raceModeOfWord(p.mode).value_or(RaceMode::GrandPrix)) {
    case RaceMode::Duel: return half(0x1E2D14A) + 6;
    case RaceMode::TimeAttack: return half(0x1E2D14C) + 0xB;
    case RaceMode::FreeRun: return 0xE;
    case RaceMode::NinetyNineTrial: return 0xF;
    case RaceMode::PacMan: return 0x10;
    case RaceMode::TwoPlayers: return 0x11;
    case RaceMode::GrandPrix:
    case RaceMode::Demo: break;
  }
  return half(0x1E2D14A);   // the Grand Prix's class (the game's default for the mode words it does not list)
}

// Whether the retire's page waits for the decision (counter past 1000: it reaches 0x424, or the leaving fade (0x259E30) ends).
bool retireDecides(Pause& p) {
  if (p.count() <= static_cast<int>(kRetireDelay)) return false;
  if (p.count() == static_cast<int>(kRetireDecision)) return true;
  return p.kit.fadeOutStep(0x25E324);
}

// 0x25CCC0, state 3 for the modes other than the Grand Prix, before the page draws: at the decision the mode's results handler runs (0x26D890, 0x26F6E0, 0x271BE8, 0x2730A8, 0x273C98 for modes 1, 2, 4, 5, 6);
// the counter is set to 0x424 and a result other than 1 ends the retire. The Free Run has no case in that switch (its results run in state 2, which never goes on to state 3: the state moves on only in the else-branch of
// state 2, which the modes 3 and 6 skip), so on this path the answer stays 1: the decision is made, the counter set, nothing ends. Not reachable (no walk); written as the code reads. An unported handler is passed on.
MenuResult retireResultsHandler(Pause& p) {
  if (!retireDecides(p)) return MenuResult{};
  if (p.is(RaceMode::FreeRun)) {
    p.counter() = kRetireDecision;
    return MenuResult{};
  }
  const MenuResult handled = stepResultsOfMode(p.kit, p.row, asWord(p.mode));
  if (handled.kind == MenuResultKind::Unported) return handled;
  endRetireWith(p, handled, 0x25E3C0);
  p.counter() = kRetireDecision;
  return MenuResult{};
}

// The retire page's result line and the rule under it.
void drawRetireTitle(Pause& p, int c) {
  MenuKit& kit = p.kit;
  const std::uint32_t resultText = exeText(0x333E20);
  const int resultWidth = kit.textWidth(0x25E3D4, 5, resultText);
  kit.colourSave(0x25E3F4, 0, 0xEB);
  kit.colourFade(0x25E420, 0xEB, asInt(byteOf(f2i(kit.gauge(0x25E408, c - 1000, 0x3C, 0x7F)))));
  const std::uint32_t resultColour = kit.colour(0x25E428, 0xEB);
  kit.text(0x25E440, 0x11, 0x140 - resultWidth / 2, 0xA8, resultText, resultColour);
  kit.colourRestore(0x25E44C, 0, 0xEB);
  kit.colourSave(0x25E458, 0, 0xE3);
  kit.colourFade(0x25E484, 0xE3, asInt(byteOf(f2i(kit.gauge(0x25E46C, c - 1000, 0x3C, 0x7F)))));
  {
    const std::uint32_t a = kit.colour(0x25E48C, 0xE3), b = kit.colour(0x25E498, 0xE3);
    gradientLine(kit, 0x25E4BC, 0x78, 0xCA, 0x208, 0xCA, a, b, 0xFFFFFF);
  }
  kit.colourRestore(0x25E4C8, 0, 0xE3);
}

// The class line in its box, and the race's lap times.
void drawRetireClassAndLaps(Pause& p, int c) {
  MenuKit& kit = p.kit;
  const int classLine = retireClassLine(p);
  kit.colourSave(0x25E570, 0, 0xEB);
  kit.colourFade(0x25E5BC, 0xEB, asInt(byteOf(f2i(127.0f - kit.gaugeEased(0x25E598, c, 0x3C, 1000, kRetireDecision, 0x7F)))));
  const std::uint32_t boxColour = kit.colour(0x25E5C4, 0xEB);
  race::helper(kit, 0x25E5E0, kHelperBox, {0x10F, 0x78, 0xAE, 0, 0, boxColour}).extra[0] = race::titlePlate(kit) + 1;   // the box behind the class line: it writes its packet inline and is not logged (site: its kick's);
                                                                                                                       // K8 R7: `extra[0]` the race's title plate + 1, which the box shows
  race::send(kit, 0x25E5F8, race::kSendPlate, race::titlePlate(kit) + 1);   // K8 F1: the send of the title plate that closes the box's batch (not logged; with the send below the page's batches are exact, D1882)
  const std::uint32_t classText = u1b::bufferText(kit.context().frame, kFormatString, {u1b::FormatArg::text(exeText(kit.exeWord(0x305558 + asWord(classLine) * 4)))});
  const int classWidth = kit.textWidth(0x25E634, 0x11, classText);
  const std::uint32_t classColour = kit.colour(0x25E650, 0xEB);
  kit.text(0x25E668, 0x11, 0x140 - classWidth / 2, 0xCC, classText, classColour);
  kit.colourRestore(0x25E674, 0, 0xEB);

  kit.colourSave(0x25E680, 8, 0xEB);
  kit.colourFade(0x25E6AC, 0xEB, asInt(byteOf(f2i(kit.gauge(0x25E694, c - 0x3DE, 0x3C, 0x7F)))));
  race::lapList(kit, p.anim);
  kit.colourRestore(0x25E6C0, 8, 0xEB);
}

// The Grand Prix's chances line.
void drawRetireChances(Pause& p, int c, int chances) {
  MenuKit& kit = p.kit;
  if (-1 < chances && p.is(RaceMode::GrandPrix)) {
    const std::uint32_t line = chances == 0 ? u1b::bufferText(kit.context().frame, 0x32BF58, {u1b::FormatArg::number(1)})
                                            : u1b::bufferText(kit.context().frame, 0x32BF80, {u1b::FormatArg::number(chances + 1)});
    const int width = kit.textWidth(0x25E720, 6, line);
    kit.colourSave(0x25E740, 0, 0xE8);
    kit.colourFade(0x25E77C, 0xE8, asInt(byteOf(f2i(127.0f - kit.gaugeEased(0x25E75C, c - 0x28, 0x3C, 0x3C0, 0x3FC, 0x7F)))));
    const std::uint32_t colour = kit.colour(0x25E784, 0xE8);
    kit.text(0x25E79C, 0x12, 0x140 - width / 2, 0x10A, line, colour);
    kit.colourRestore(0x25E7A8, 0, 0xE8);
  }
}

// RETRY's and QUIT GP's two washes.
void drawRetireWashes(Pause& p, int c) {
  MenuKit& kit = p.kit;
  if (0x78 < c) {   // the choice's two washes: RETRY's row and QUIT GP's, one fading in, the other out
    if (p.timer() != 0x1E) p.timer() += 1;
    const int in = f2i(kit.gauge(0x25E810, asInt(p.timer()), 0x1E, 0x40));
    kit.fill(0x25E830, kStackRect, 0x1B8, (1 - p.cur()) * 0x14 + 0x18B, 0x78, 0x10, asWord(in << 24), 0xFFFFFF, 1);
    const int out = f2i(kit.gauge(0x25E864, 0x1E - asInt(p.timer()), 0x1E, 0x40));
    kit.fill(0x25E884, kStackRect, 0x1B8, p.cur() * 0x14 + 0x18B, 0x78, 0x10, asWord(out << 24), 0xFFFFFF, 1);
  }
}

// The two choices' labels sliding in, and the rule under them.
void drawRetireChoice(Pause& p, int c) {
  MenuKit& kit = p.kit;
  kit.colourSave(0x25E890, 0, 0xEB);
  kit.colourSave(0x25E8A4, 1, 0xE3);
  kit.colourFade(0x25E8D8, 0xEB, asInt(byteOf(f2i(127.0f - kit.gaugeEased(0x25E8C0, c - 0x28, 0x3C, 0x3C0, 0x3FC, 0x7F)))));
  kit.colourFade(0x25E90C, 0xE3, asInt(byteOf(f2i(127.0f - kit.gaugeEased(0x25E8F4, c - 0x28, 0x3C, 0x3C0, 0x3FC, 0x7F)))));
  const int labelX = f2i(kit.gauge(0x25E920, c - 0x28, 0x3C, 0x3C) + 400.0f);
  const std::uint32_t retryColour = kit.colour(0x25E944, 0xEB);
  kit.text(0x25E95C, 0x12, labelX, 0x18B, exeText(0x333E28), retryColour);
  const bool grandPrix = p.is(RaceMode::GrandPrix);
  const std::uint32_t quitColour = kit.colour(grandPrix ? 0x25E97C : 0x25E9A8, 0xEB);
  kit.text(grandPrix ? 0x25E994 : 0x25E9C0, 0x12, labelX, 0x19F, exeText(grandPrix ? 0x333E30 : 0x333E38), quitColour);   // QUIT GP in the Grand Prix, the other modes' second item otherwise
  const int ruleLength = f2i(kit.gauge(0x25E9D4, c - 0x28, 0x3C, 200));
  {
    const std::uint32_t a = kit.colour(0x25E9EC, 0xE3), b = kit.colour(0x25E9F8, 0xE3);
    gradientLine(kit, 0x25EA1C, 0x280, 0x19B, 0x280 - ruleLength, 0x19B, a, b, 0xFFFFFF);
  }
  kit.colourRestore(0x25EA28, 0, 0xEB);
  kit.colourRestore(0x25EA34, 1, 0xE3);
}

// QUIT GP's notice above the page.
void drawRetireNotice(Pause& p, int c) {
  MenuKit& kit = p.kit;
  if (p.cur() == 1 && p.is(RaceMode::GrandPrix)) {   // QUIT GP: the "Retired from Grand Prix" line settles above the page
    kit.colourSave(0x25EA60, 0, 0xEB);
    kit.colourFade(0x25EA94, 0xEB, asInt(byteOf(f2i(127.0f - kit.gauge(0x25EA74, c - 1000, 0x3C, 0x7F)))));
    const std::uint32_t retired = exeText(0x32BCB0);
    const int width = kit.textWidth(0x25EAA8, 5, retired);
    p.w[kPointerX] = asWord(0x140 - width / 2);
    p.w[kPointerY] = asWord(f2i(30.0f - kit.gauge(0x25EAD4, c - 1000, 0x3C, 0x1E)));
    const std::uint32_t colour = kit.colour(0x25EAF4, 0xEB);
    kit.text(0x25EB0C, 0x11, asInt(p.w[kPointerX]), asInt(p.w[kPointerY]) + 0xB2, retired, colour);
    kit.colourRestore(0x25EB18, 0, 0xEB);
  }
}

// One arrow's packet (`0x25ED84` to `0x25EF1C`, K10: docs/status/k10/retire.md): the GIF tag `0x2126C000_00008003` (registers 0x51) is one untextured, alpha-blended triangle of three vertices. Vertex k is
// the table's (x, y) pair `6 pass + 2 k` moved to the cursor's row (`0x14` a row) and, every 60 ticks, 0x14 to the right or back (the passes 1 and 2 opposite to pass 0); x is written in sixteenths, y in eighths
// of the GS's units, about the menus' draw offset (x 0x6C0, y 0xF20 in the frame's lines). Each vertex fetches the colour 0xE3; pass 2's red, green and blue are 0 (its alpha the colour's): the dark inner arrow.
// The kit's packet keeps the first two vertices as the game writes them; the triangle the builder draws is the `RaceTriangle` request of the same site (the packet is not logged).
constexpr Site kArrowPacket = 0x25EF1C, kArrowColour = 0x25EE98;   // the packet's kick (the request takes the same site: the builder pairs them by it) and the vertex's colour fetch
constexpr int kArrowColourId = 0xE3;
constexpr std::uint32_t kAlphaByte = 0xFF000000u;   // pass 2 keeps the colour's alpha alone
constexpr int kFrameThirdX = 0xC, kFrameThirdY = 0;   // the frame's two words after the copied table (pass 2's third vertex), written by the code after the copy

void retireArrow(Pause& p, int c, int pass, const std::array<int, kLeaveWords>& t) {
  constexpr int kBaseX = 0x8FE, kBaseY = 0x10B2, kOffsetX = 0x6C0, kOffsetY = 0xF20, kRowStep = 0x14, kSwing = 0x14;
  MenuKit& kit = p.kit;
  const std::size_t base = static_cast<std::size_t>(pass) * 6;
  const int phase = (c % 0x78) / 0x3C;
  const int swing = (pass < 1 ? phase % 2 : (phase + 1) % 2) * kSwing;
  std::array<std::uint32_t, 4> vertex{};
  std::array<std::uint32_t, 6> screen{};
  std::uint32_t colour = 0;
  for (std::size_t k = 0; k < 3; ++k) {
    const int x = swing + t[base + 2 * k] + kBaseX;
    const int y = p.cur() * kRowStep + t[base + 1 + 2 * k] + kBaseY;
    colour = kit.colour(kArrowColour, kArrowColourId);
    if (k < 2) {
      vertex[2 * k] = asWord(x * 0x10);
      vertex[2 * k + 1] = asWord(y * 8);
    }
    screen[2 * k] = asWord(x - kOffsetX);
    screen[2 * k + 1] = asWord(y - kOffsetY);
  }
  kit.directPacket(kArrowPacket, 0x8003, vertex);
  if (pass == 2) colour &= kAlphaByte;
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::RaceTriangle), kArrowPacket, {screen[0], screen[1], screen[2], screen[3], screen[4], screen[5], colour});
}

// The three arrows right of the choice: a pulse of two sizes (the table's y halves eased), the passes 2, 1 and 0. The table is the executable's 16 words at `0x32BF10`; the frame holds two more, 12 and 0 (the
// third vertex of pass 2), which the game writes after its copy. Then the page's three washes.
void drawRetireArrows(Pause& p, int c) {
  MenuKit& kit = p.kit;
  kit.colourSave(0x25EB4C, 1, 0xE3);
  kit.colourFade(0x25EB88, 0xE3, asInt(byteOf(f2i(127.0f - kit.gaugeEased(0x25EB68, c - 0x28, 0x3C, 0x3C0, 0x3FC, 0x7F)))));
  if (0x50 < c) {
    std::array<int, kLeaveWords> t{};
    for (std::uint32_t i = 0; i < 16; ++i) t[i] = asInt(kit.exeWord(0x32BF10 + i * 4));
    t[16] = kFrameThirdX;
    t[17] = kFrameThirdY;
    constexpr Site kScale0[2] = {0x25EBE0, 0x25EC30}, kScale[4] = {0x25EC7C, 0x25ECC8, 0x25ED14, 0x25ED60};
    const auto scale = [&](int value, Site site, int phase) { return f2i(static_cast<float>(value) * kit.gaugeEased(site, phase, 0x1E, 0x1E, 0x3B, 0xB) / 10.0f); };
    for (int pass = 2; pass >= 0; --pass) {
      if (pass == 0) {
        t[1] = scale(t[1], kScale0[0], (c + 0x3C) % 0x3C);
        t[3] = scale(t[3], kScale0[1], (c + 0x3C) % 0x3C);
      } else {
        t[7] = scale(t[1], kScale[0], c % 0x3C);
        t[9] = scale(t[3], kScale[1], c % 0x3C);
        t[13] = scale(t[7], kScale[2], c % 0x3C);
        t[15] = scale(t[9], kScale[3], c % 0x3C);
      }
      retireArrow(p, c, pass, t);
    }
  }
  kit.colourRestore(0x25EF2C, 1, 0xE3);
  kit.fill(0x25EF5C, kStackRect, 0, 0, 0x280, 0xA4, 0x80000000, 0xFFFFFF, 0);
  kit.fill(0x25EF8C, kStackRect, 0, 0x1C0, 0x280, -0xA4, 0x80000000, 0xFFFFFF, 0);
  kit.fill(0x25EFB4, kStackRect, 0, 0, 0x280, 0x1C0, 0x80200000, 0xFFFFFF, 1);
}

// The input: before counter 1000 Up and Down choose the row (a cue each), a decision jumps to 1000 (cue 2, the page fades); at 0x424 the page acts.
void stepRetireInput(Pause& p, int chances) {
  MenuKit& kit = p.kit;
  const MenuPad& pad = kit.pads().pad[0];
  const bool decided = p.count() < 0x3E9 && (p.count() < 0xA1 || p.timer() != 0x1E || pad.decision == 0);
  if (!decided) {
    if (p.count() == static_cast<int>(kRetireDecision)) {
      if (p.is(RaceMode::GrandPrix)) {
        career::Record& record = kit.record();
        const std::int32_t combined = record.difficulty * 5 + static_cast<std::int32_t>(kit::ext::runner::prefixHalf(kit, 0x1E2D14A));
        race::helper(kit, 0x25F038, kHelperHistory, {0, asWord(combined), 0xE, kit::ext::runner::prefixHalf(kit, 0x1E2D14E)});
        career::HistoryPush push;
        push.mode_kind = 0;
        push.mode_code = static_cast<std::uint8_t>(combined);
        push.result = 0xE;
        push.detail = kit::ext::runner::prefixHalf(kit, 0x1E2D14E);
        push.car = static_cast<std::uint8_t>(kit.exeHalf(0x304A48 + asWord(record.selected_car) * 12));
        push.course = static_cast<std::uint8_t>(kit.state().race.course);
        push.direction = static_cast<std::uint8_t>(kit.state().race.direction);
        push.time_word = career::history_time_word(asWord(p.mode), kit.state().race.modeSub, 0, kit.state().race.raceTime);
        career::push_history(record, push);
      }
      if (p.cur() == 0) {   // RETRY: the race restarts (result 2)
        kit::ext::runner::setPrefixHalf(kit, 0x1E2D142, 1);
        p.result = 2;
        p.state() = kStateOpening;
        race::animationRelease(kit, 0x25F064, p.anim);
      } else if (p.is(RaceMode::GrandPrix)) {   // QUIT GP: the leave
        p.counter() = 0;
        p.state() = kStateLeave;
        p.cursor() = 0;
        race::animationRelease(kit, 0x25F08C, p.anim);
      } else {   // the other modes: the page waits for their handler's answer
        p.counter() -= 1;
      }
    } else if (p.count() < 1000) {
      kit.sound(0x25F0B0, SoundFn::Cue, {2, 0xFFFF, 3});
      p.counter() = 1000;
    }
  }
  if (p.count() < 1000 && -1 < chances) {
    const std::uint16_t pressed = pad.pressed;
    if ((pressed & 0x1000) != 0 && p.cur() == 1) {
      kit.sound(0x25F108, SoundFn::Cue, {0, 0xFFFF, 3});
      p.timer() = 0;
      p.cursor() = 0;
    }
    if ((pressed & 0x4000) != 0 && p.cur() == 0) {
      kit.sound(0x25F13C, SoundFn::Cue, {0, 0xFFFF, 3});
      p.timer() = 0;
      p.cursor() = 1;
    }
  }
  if ((p.timer() < 0x1E || p.count() < 0x118) && pad.decision != 0) {
    p.counter() = 0x119;
    p.timer() = 0x1E;
  }
  if (chances == -1) p.cursor() = 1;
  const bool wrap = p.count() == 0x118;
  p.counter() += 1;
  if (wrap) p.counter() = 0xA0;
}

// 0x25CCC0, state 3: the retire page. The lap times of the race (`0x2C2B88`), the class line, and RETRY / QUIT GP with the choice's two washes. The cursor row 0 is RETRY, 1 QUIT GP.
void stateRetirePage(Pause& p) {
  const int c = p.count();
  drawRetireTitle(p, c);
  drawRetireClassAndLaps(p, c);
  const int chances = chancesLeft(p);
  drawRetireChances(p, c, chances);
  drawRetireWashes(p, c);
  drawRetireChoice(p, c);
  drawRetireNotice(p, c);
  race::send(p.kit, 0x25EB38, race::kSendPacket0 + 4 * 3);   // K8 F1: the send that closes the lap rows, the chances line and RETRY / QUIT GP (the common file's packet 3: font 0x12; not logged)
  drawRetireArrows(p, c);
  stepRetireInput(p, chances);
}


// 0x25CCC0, state 4: the leave. The page fades for 460 ticks (a decision cuts it to 400), then the record's event log is told, the menus' Grand Prix runner is entered and the pause ends (result 4).
void stateLeave(Pause& p) {
  MenuKit& kit = p.kit;
  if (p.count() < 400 && kit.listConfirm(0x25F1CC, 0) != 0) p.counter() = 400;
  if (0x1CB < p.count()) {
    const int classWord = static_cast<std::int16_t>(kit::ext::runner::prefixHalf(kit, 0x1E2D14A));
    const std::int32_t kind = classWord != 0 ? (classWord == 5 ? 2 : 1) : 0;
    const std::int32_t combined = kit.record().difficulty * 5 + classWord;
    const bool over = chancesLeft(p) == -1;
    race::helper(kit, over ? 0x25F230 : 0x25F26C, kHelperAward, {over ? 10u : 9u, asWord(kind), asWord(combined), 0});
    career::raise_award(kit.record(), over ? 10 : 9, kind, combined, 0);
    p.state() = kStateOpening;
    kit.word(word::kSubMode) = 0;
    if (p.is(RaceMode::GrandPrix)) {
      kit::ext::runner::setPrefixHalf(kit, 0x1E2D14E, 0);
      kit.enterScreen(0x25F2A4, 0x1B, 5, 1);
      kit.word(word::kState) = 0x11;
      kit.word(blockIndex(0x1E30870)) = 1;
      kit.word(blockIndex(0x1E30850)) = 0;
    }
    kit.word(word::kPrelude) = kPreludeNone;
    p.result = 4;
  }
  race::leaveText(kit, 0x25F2D8, p.count(), kit.state().outside[kOutsideLetters], 0x1FFFB00);
  kit.fill(0x25F324, kStackRect, 0, 0, 0x280, 0xA4, 0x80000000, 0xFFFFFF, 0);
  kit.fill(0x25F354, kStackRect, 0, 0x1C0, 0x280, -0xA4, 0x80000000, 0xFFFFFF, 0);
  kit.fill(0x25F74C, kStackRect, 0, 0, 0x280, 0x1E8, 0x80200000, 0xFFFFFF, 1);
  p.counter() += 1;
}

}  // namespace

MenuResult stepPauseGame(MenuKit& kit, std::size_t row) {
  MenuState& state = kit.state();
  Pause p{kit, state.screen[row].data(), row, {}};
  p.anim = race::animationOf(&p.w[kAnimation]);
  p.mode = asInt(state.outside[kOutsideMode]);
  p.port = asInt(state.outside[kOutsidePort]);
  readItems(p);
  const std::uint32_t lettersModel = state.outside[kOutsideLetters];

  race::helper(kit, 0x25CF5C, kHelperDrawState, {0, 0, 1, 1, 0, 0, 0});
  kit.drawState(0x25CF84, {1, 6, 0x40, 1, 0, 0, 1, 2});

  switch (p.state()) {
    case kStateOpening:
      kit.sound(0x25D08C, SoundFn::Cue, {0xB, 0xFFFF, 3});
      p.cursor() = 0;
      p.state() += 1;
      p.counter() = 0;
      p.timer() = 0;
      break;
    case kStateClosing:
      race::helper(kit, 0x25D0E0, kHelperFade, {0, 0, 0, asWord((asInt(p.timer()) * 0x7F) / 0x3C)});
      p.timer() += 1;
      if (p.timer() == 0x3C) {
        p.state() = kStateOpening;
        p.result = 2;
        p.timer() = 0;
      }
      stateList(p, lettersModel);
      break;
    case kStateList:
      stateList(p, lettersModel);
      break;
    case kStateRetireFade:
      if (p.is(RaceMode::FreeRun) || p.is(RaceMode::TwoPlayers)) {
        const MenuResult handled = stateRetireResults(p);
        if (handled.kind == MenuResultKind::Unported) return handled;
      } else {
        stateRetireFade(p);
      }
      break;
    case kStateSound:
      stateSound(p);
      p.counter() += 1;
      break;
    case kStateRetirePage:
      if (!p.is(RaceMode::GrandPrix)) {
        const MenuResult handled = retireResultsHandler(p);
        if (handled.kind == MenuResultKind::Unported) return handled;
      }
      stateRetirePage(p);
      break;
    case kStateLeave:
      stateLeave(p);
      break;
    default:   // the game's switch has no case for the other state words (5 to 9, 11 to 19, above 20): no state of the pause's writes one; the jump table's default is the tail that counts the tick (as the sound page's)
      p.counter() += 1;
      break;
  }
  race::storeAnimation(p.anim, &p.w[kAnimation]);

  // The epilog: the tail packet and its kick (the end of the oracle's scope), the result, and the result helper for a pause that ends.
  kit.directPacket(0x25F7DC, 0x8004, {});
  if (p.result == 1) p.result = asInt(p.state()) + 6;
  if (p.result == 2 || p.result == 4 || p.result == 5) race::helper(kit, 0x25F820, kHelperResult, {});
  MenuResult out;
  out.kind = (p.result == 0 || p.result == 2 || p.result == 4 || p.result == 5) ? MenuResultKind::Exit : MenuResultKind::Stay;
  out.code = asWord(p.result);
  return out;
}

}  // namespace kamata::ui::menu
