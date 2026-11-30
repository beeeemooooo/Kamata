#include "ui/menu/kit/ext/card_menu.h"

#include <cstring>
#include <string_view>

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/resource_load.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::card {

namespace {

namespace u1b = kit::ext::u1b;
using Arg = u1b::FormatArg;
using view::MenuPrimitive;

// ---- Sites (the trace's return addresses inside the shared functions; the ones no walk reaches are the `jal` address plus 8 read from the disassembly) -------------------------------------------------------------------
// `0x2A9AF8`.
constexpr Site kLoadFirst = 0x2A9B68, kLoadSecond = 0x2A9BC8;
// `0x2AA668`: the cursor, the information line in each mode (load 0x30 at 0x2AA7D4; save 0x21 at 0x2AA7E4, not reached by a walk), the decision.
constexpr Site kPickNav = 0x2AA7B4, kPickTextLoad = 0x2AA7D4, kPickTextSave = 0x2AA7E4, kPickDecide = 0x2AA8A4;
// `0x2A9E50`.
constexpr Site kRowColour = 0x2A9F28, kRowText = 0x2A9F40, kMarkColour = 0x2A9F84, kMarkSprite = 0x2A9FA4, kBarSave = 0x2A9FB0, kBarGauge = 0x2A9FC0, kBarFade = 0x2A9FE0, kBarWidth = 0x2A9FEC, kBarEase = 0x2AA004;
constexpr Site kBarColourA = 0x2AA044, kBarBack = 0x2AA05C, kBarColourB = 0x2AA064, kBarFront = 0x2AA084, kBarRestore = 0x2AA090, kCursorColour = 0x2AA098, kCursorSprite = 0x2AA0B8;
constexpr Site kNoDataColour = 0x2AA0FC, kNoDataText = 0x2AA114;
constexpr Site kNameColour = 0x2AA14C, kNameText = 0x2AA164, kDifficultyColour = 0x2AA1B4, kDifficultyText = 0x2AA1CC, kDistanceColour = 0x2AA230, kDistanceText = 0x2AA248;
constexpr Site kCarsColour = 0x2AA288, kCarsText = 0x2AA2A0, kEnginesColour = 0x2AA2E0, kEnginesText = 0x2AA2F8;

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kPickTextIdLoad = 0x30, kPickTextIdSave = 0x21;
constexpr std::uint32_t kFormatFile = 0x3344F0, kFormatDifficulty = 0x32F768, kFormatDistance = 0x32F778, kFormatCars = 0x32F790, kFormatEngines = 0x32F7A0, kNoDataAddress = 0x32F748;
constexpr std::uint32_t kFormatMilesPlain = 0x334550, kFormatMilesThousands = 0x334558, kFormatMilesMillions = 0x32F808;   // `0x2AB1A0`'s three forms of the distance
constexpr std::uint32_t kDifficultyAddress[3] = {0x3344F8, 0x334500, 0x334508};                                           // the three difficulty words the game lists on its stack
constexpr std::uint32_t kExcludedCars = 0x3344E8;   // `0x2A9D78`: the six car numbers the "cars" figure does not count
constexpr std::size_t kExcludedCount = 6;
constexpr std::uint32_t kAngleLimit = 0x3339E4, kAngleWrap = 0x3339E8;   // the save-slot scene's turn: the limit and the full turn (gp - 0x6C8C, gp - 0x6C88)
constexpr int kColourText = 0xFB, kColourCursor = 0xF8;
constexpr std::uint16_t kSceneSaveSlots = view::kindOf(view::MenuSceneKind::SaveSlots);

std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
int toInt(float v) { return static_cast<int>(v); }
float realOf(std::uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, sizeof f);
  return f;
}
std::uint32_t bitsOf(float f) {
  std::uint32_t bits;
  std::memcpy(&bits, &f, sizeof bits);
  return bits;
}

std::size_t slotOf(std::int32_t selected) { return static_cast<std::size_t>(selected) < 3 ? static_cast<std::size_t>(selected) : 0; }

// `0x2AA908`'s sites and numbers: the cursor, the two words, the decision; the words' addresses, the letters' scale (gp - 0x6C90), their places and the lit and dim modes.
constexpr Site kAskNav = 0x2AA970, kAskYes = 0x2AA9FC, kAskNo = 0x2AAA2C, kAskDecide = 0x2AAA34;
constexpr std::uint32_t kYesAddress = 0x334530, kNoAddress = 0x334538, kLetterScale = 0x3339E0;
constexpr float kYesX = 125.0f, kNoX = 420.0f, kAnswerY = 188.0f;
constexpr std::uint32_t kLettersLit = 0xB000, kLettersDim = 0xB500;
constexpr std::uint32_t kAskWaitMax = 0x79, kAskWaitDone = 0x96;   // the information line's wait before the cursor's own text
constexpr int kColourLine = 0xF3;

// `0x2AB1A0(buffer, thousands)`: the career distance's figure in thousands, in one of three forms.
std::uint32_t milesText(view::MenuCallFrame& frame, std::int32_t thousands) {
  if (thousands < 1000) return u1b::bufferText(frame, kFormatMilesPlain, {Arg::number(thousands)});
  if (thousands > 999999) return u1b::bufferText(frame, kFormatMilesMillions, {Arg::number(thousands / 1000000), Arg::number((thousands / 1000) % 1000), Arg::number(thousands % 1000)});
  return u1b::bufferText(frame, kFormatMilesThousands, {Arg::number(thousands / 1000), Arg::number(thousands % 1000)});
}

// `0x2A9D78` and `0x2A9E08`: how many of the slot's 27 cars have been won (state above 1); the first figure leaves out the six cars the game lists in a table of the executable.
int carsWon(MenuKit& kit, const SlotSummary& slot, bool leaveOut) {
  int count = 0;
  std::size_t next = 0;
  for (std::size_t car = 0; car < 27; ++car) {
    if (leaveOut && next < kExcludedCount && kit.exeByte(kExcludedCars + static_cast<std::uint32_t>(next)) == car) ++next;
    else if (slot.carStates[car] > 1) ++count;
  }
  return count;
}

// The slot's details on the right (`0x2A9E50`'s second half): the name, the difficulty, the distance and the two counts, or the empty file's word.
void drawDetails(MenuKit& kit, const SlotSummary& slot) {
  view::MenuCallFrame& frame = kit.context().frame;
  if (slot.used == 0) {
    kit.text(kNoDataText, 6, 0x168, 0x110, exeText(kNoDataAddress), kit.colour(kNoDataColour, kColourText));
    return;
  }
  std::size_t length = 0;
  while (length < slot.name.size() && slot.name[length] != 0) ++length;
  const std::uint32_t name = runtimeText(frame, std::string_view(reinterpret_cast<const char*>(slot.name.data()), length));
  kit.text(kNameText, 6, 0x168, 0x110, name, kit.colour(kNameColour, kColourText));
  // [Departure: the game indexes its three difficulty words by the byte unchecked, reading its own stack beyond them; the index is kept in range here.]
  const std::uint32_t difficulty = kDifficultyAddress[static_cast<std::size_t>(slot.difficulty < 0 ? 0 : slot.difficulty) % 3];
  kit.text(kDifficultyText, 6, 0x168, 0x120, u1b::bufferText(frame, kFormatDifficulty, {Arg::text(exeText(difficulty))}), kit.colour(kDifficultyColour, kColourText));
  const std::uint32_t miles = milesText(frame, static_cast<std::int32_t>(slot.distance) / 1000);
  kit.text(kDistanceText, 6, 0x168, 0x131, u1b::bufferText(frame, kFormatDistance, {Arg::text(miles)}), kit.colour(kDistanceColour, kColourText));
  kit.text(kCarsText, 6, 0x168, 0x140, u1b::bufferText(frame, kFormatCars, {Arg::number(carsWon(kit, slot, true))}), kit.colour(kCarsColour, kColourText));
  kit.text(kEnginesText, 6, 0x168, 0x14F, u1b::bufferText(frame, kFormatEngines, {Arg::number(carsWon(kit, slot, false))}), kit.colour(kEnginesColour, kColourText));
}

}  // namespace

void setTextId(MenuKit& kit, Site site, std::uint32_t id) {
  kit.append(MenuPrimitive::TextId, site, {id});
  kit.word(word::kTextId) = id;
}

int cardUi(MenuKit& kit, UiState& state, Header& header, Directory& directory) {
  switch (state.step) {
    case 0:
      initHeader(header, 0, 0);   // `0x2A93D8`: the records of both ports (result not asked yet), the data buffer cleared
      directory = Directory{};
      state.step = 1;
      [[fallthrough]];
    case 1:
      if (resourceLoad(kit, kLoadFirst, 0x2A0, 2, 2) == 1) state.step = 2;   // (the answer 2 stores two loader pointers, unlogged words outside the block)
      return 0;
    case 2:
      if (resourceLoad(kit, kLoadSecond, 0x2EA, 1, 2) == 1) state.step = 3;
      return 0;
    case 3:   // `0x293A78` cuts the icon pack into its eight files: the reference machine's reader takes one poll more than it answers on (a recorded wait)
      if (state.sectionPolls == 0) {
        ++state.sectionPolls;
        return 0;
      }
      state.sectionPolls = 0;
      state.step = 4;
      return 0;
    case 4:   // the names of the pack's files are put in place (`icon.sys` and the three icons of each of the two sets): nothing visible
      state.step = 0;
      return 1;
    default:
      return 0;
  }
}

int pickFile(MenuKit& kit, PickState& state, const Header& header, int ticks, int mode, std::int32_t& selected) {
  if (state.step == 0) {
    state.answer = 0;
    state.step = 1;
  } else if (state.step != 1) {
    return 0;
  }
  if (header.result + 1 < 2) {   // the card answered well (or "no card yet")
    if (ticks > 0xF && kit.listNav(kPickNav, 3, 0, 0, 0)) {
      if (mode == 0) setTextId(kit, kPickTextLoad, kPickTextIdLoad);
      else setTextId(kit, kPickTextSave, kPickTextIdSave);
      selected = static_cast<std::int32_t>(kit.word(word::kSelV));
      return 0;
    }
    if (kit.listConfirm(kPickDecide, 0) != 0) {
      state.step = 0;
      return -1;
    }
  }
  if (kit.pads().pad[0].cancel == 0) return 0;
  state.step = 0;
  return -2;
}

void drawFileList(MenuKit& kit, const Header& header, const Directory& directory, std::int32_t selected, std::int32_t ticks) {
  if (header.count == 0 || header.result + 1 >= 2) return;
  view::MenuCallFrame& frame = kit.context().frame;
  const std::size_t sel = slotOf(selected);
  std::uint32_t lastRow = 0;
  for (std::size_t i = 0; i < 3; ++i) {
    lastRow = u1b::bufferText(frame, kFormatFile, {Arg::number(static_cast<std::int32_t>(i + 1))});
    const std::uint32_t colour = kit.colour(kRowColour, i == sel ? kColourCursor : kColourText);
    kit.text(kRowText, 0, 0x28, static_cast<int>(i) * 0x14 + 0x5A, lastRow, colour);
  }
  const int rowY = static_cast<int>(sel) * 0x14;
  kit.sprite(kMarkSprite, 0x5F, 10, rowY + 0x5A, 0xFFFFFF, 1, kit.colour(kMarkColour, kColourText));
  kit.colourSave(kBarSave, 0, kColourText);
  kit.colourFade(kBarFade, kColourText, toInt(127.0f - kit.gauge(kBarGauge, ticks, 0x12, 0x7F)));
  const int width = kit.textWidth(kBarWidth, 0, lastRow);   // the last row's text, still in the game's buffer
  const int eased = toInt(kit.gauge(kBarEase, ticks, 0x12, width / 2));
  kit.spriteWidth(kBarBack, 0x54, 0x1C, rowY + 0x56, eased * 2 + 0xE, kit.colour(kBarColourA, kColourText));
  kit.sprite(kBarFront, 0x58, eased * 2 + 0x2A, rowY + 0x56, 0xFFFFFF, 1, kit.colour(kBarColourB, kColourText));
  kit.colourRestore(kBarRestore, 0, kColourText);
  kit.sprite(kCursorSprite, 0x5F, 0x14F, 0x10E, 0xFFFFFF, 1, kit.colour(kCursorColour, kColourText));
  drawDetails(kit, directory[sel]);
}

// The turn advances a hundredth of a radian a call and wraps at a full turn (floats of the executable). [The slots' own eased angles toward the chosen one are the scene's: not modelled, not compared.]
void saveSlotsScene(MenuKit& kit, Site site, const Header& header, const Directory& directory, std::int32_t selected, std::int32_t ticks, std::uint32_t& angle) {
  float turn = static_cast<float>(static_cast<double>(realOf(angle)) + 0.01);
  if (kit.exeReal(kAngleLimit) < turn) turn -= kit.exeReal(kAngleWrap);
  angle = bitsOf(turn);
  note(kit, site, kSaveScreen, 0, header);
  std::uint32_t usedBits = 0;
  for (std::size_t i = 0; i < directory.size(); ++i) usedBits |= directory[i].used != 0 ? 1u << i : 0u;
  kit::ext::runner::sceneWords(kit, kSceneSaveSlots, site, {asWord(selected), usedBits, angle, asWord(ticks)});
}

int yesNo(MenuKit& kit, std::uint32_t& step, std::int32_t& answer) {
  if (step == 0) {   // the question starts on NO (the cursor word 1) with the answer NO
    kit.word(word::kSelH) = 1;
    step = 1;
    answer = 0;
  } else if (step != 1) {
    return -1;
  }
  if (kit.listNav(kAskNav, 2, 3, 0, 0)) {
    if (kit.word(word::kSelH) == 0) answer = 1;
    else if (kit.word(word::kSelH) == 1) answer = 0;
  }
  const float scale = kit.exeReal(kLetterScale);
  letters3d(kit, kAskYes, exeText(kYesAddress), answer == 1 ? kLettersLit : kLettersDim, kYesX, kAnswerY, scale);
  letters3d(kit, kAskNo, exeText(kNoAddress), answer != 0 ? kLettersDim : kLettersLit, kNoX, kAnswerY, scale);
  if (kit.listConfirm(kAskDecide, 0) == 0) return -1;
  step = 0;
  return answer;
}

void centredText(MenuKit& kit, std::uint32_t text, int y, Site width, Site colour, Site draw) {
  const int w = kit.textWidth(width, 8, text);
  kit.text(draw, 8, (0x280 - w) / 2, y, text, kit.colour(colour, kColourText));
}

void sweepingLine(MenuKit& kit, std::int32_t& counter, Site gauge, Site colourA, Site colourB, Site line) {
  const int at = counter++;
  const int half = static_cast<int>(kit.gauge(gauge, at, 0x12, 0x13B));
  const std::uint32_t a = kit.colour(colourA, kColourLine);
  const std::uint32_t b = kit.colour(colourB, kColourLine);
  gradientLine(kit, line, 0x140 - half, 0x80, half + 0x140, 0x80, a, b, 0xFFFFFF);
}

void questionLine(MenuKit& kit, std::uint32_t& asked, Site firstSite, std::uint32_t firstText, Site cursorSite, std::uint32_t cursorBase) {
  const std::uint32_t cursor = kit.word(word::kSelH);
  if (asked < kAskWaitMax && cursor != 0) {
    ++asked;
    setTextId(kit, firstSite, firstText);
  } else {
    asked = kAskWaitDone;
    setTextId(kit, cursorSite, cursor + cursorBase);
  }
}

}  // namespace kamata::ui::menu::kit::ext::card
