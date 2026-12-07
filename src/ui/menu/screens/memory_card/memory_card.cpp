#include "ui/menu/screens/memory_card/memory_card.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/prelude.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/memory_card/memory_card_internal.h"

namespace kamata::ui::menu {

namespace memory_card {

namespace {

using card::setTextId;

// ---- Sites of `0x2ADFD8` (the trace's return addresses; those no walk reaches are the `jal` address plus 8 read from the executable) ------------------------------------------------------------------------------------
constexpr Site kLayout = 0x2AE080, kTextSetup = 0x2AE088, kHintSetup = 0x2AE090;           // state 0
constexpr Site kTextWait = 0x2AE18C, kHintWait = 0x2AE194;                                 // state 2
constexpr Site kTextList = 0x2AE1F0;                                                        // state 3
constexpr Site kHintCreate = 0x2AE208;                                                      // state 9
constexpr Site kTextCreating = 0x2AE220;                                                    // state 10
constexpr Site kTextRead = 0x2AE238;                                                        // state 4
constexpr Site kTextSaving = 0x2AE3FC;                                                      // state 7 (the slot save's own call is noted at 0x2AE404)
constexpr Site kTextSaved = 0x2AE418, kHintSaved = 0x2AE420;                                // state 8
constexpr Site kTextAnother = 0x2AE1D0, kHintAnother = 0x2AE1D8;                            // state 0x10
constexpr Site kTextDone = 0x2AE6E4, kHintDone = 0x2AE6EC, kDoneWidth = 0x2AE768, kDoneColour = 0x2AE784, kDoneText = 0x2AE79C;   // state 0x13
constexpr Site kDoneGauge = 0x2AE7B8, kDoneColourA = 0x2AE7D8, kDoneColourB = 0x2AE7E4, kDoneLine = 0x2AE808, kDoneDecide = 0x2AE810;
// The two questions' (state 6 "OVERWRITE DATA?", state 0x11 "EXIT WITHOUT SAVING?"): the hint, the text's width, colour and draw, the sweeping line's four calls, the information line's two texts.
struct QuestionSites {
  Site hint, width, colour, text, gauge, lineColourA, lineColourB, line, cursorText, firstText;
};
constexpr QuestionSites kOverwriteSites{0x2AE278, 0x2AE2B8, 0x2AE2D4, 0x2AE2EC, 0x2AE308, 0x2AE328, 0x2AE334, 0x2AE358, 0x2AE3D8, 0x2AE3E8};
constexpr QuestionSites kExitSites{0x2AE4E4, 0x2AE56C, 0x2AE588, 0x2AE5A0, 0x2AE5BC, 0x2AE5DC, 0x2AE5E8, 0x2AE60C, 0x2AE680, 0x2AE690};
// Screen 0x19's entry in the dispatcher (`0x250244`): the enters and the layout block on the step's 1 and on its 2.
constexpr Site kEnterStatusOnSaved = 0x25027C, kEnterCarouselOnSaved = 0x250294, kLayoutOnSaved = 0x2502B4;
constexpr Site kEnterStatusOnLeft = 0x2502E4, kEnterCarouselOnLeft = 0x2502F8, kLayoutOnLeft = 0x250318;
// The bottom: the title with its two lines, the fill, the file list (its sites are its own) and the slots' scene.
constexpr Site kTitleColour = 0x2AEB1C, kTitleText = 0x2AEB34, kLineColourA = 0x2AEB3C, kLineColourB = 0x2AEB48, kLineA = 0x2AEB6C, kLineColourC = 0x2AEB74, kLineB = 0x2AEB98;
constexpr Site kFill = 0x2AEBE8, kScene = 0x2AEC04;

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kWaitText = 0x3E, kWorkingText = 0x26, kSavedText = 0x27, kAnotherText = 0x1F;
constexpr int kHintSetDone = 0xB;
constexpr std::uint32_t kTitleAddress = 0x32FB50;
// The fill's rectangle is on `0x2ADFD8`'s stack: its address (the oracle's) depends on the caller's depth.
constexpr std::uint32_t kStackRectUnderNames = 0x1FFFE40;   // called by the name entry's state 6 (W13, W14)
constexpr std::uint32_t kStackRectUnderDispatcher = 0x1FFFEA0;   // called by the dispatcher's case 0x19 (W14c)
constexpr std::uint32_t kRectColour = 0x60010101;
constexpr int kColourText = 0xFB, kColourLine = 0xF3;
constexpr std::uint32_t kSaveCompleteText = 0x32FB40;   // the executable's text the code copies into the shared buffer before it draws it (a format record without arguments)
constexpr std::uint32_t kInitialBusy = 3;
constexpr std::uint32_t kOverwriteWords = 0x32FB30, kExitWords = 0x32F848;   // the two questions' texts, copied into the shared buffer before they are drawn
constexpr std::uint32_t kOverwriteFirst = 0x23, kOverwriteCursor = 0x24, kExitFirst = 0x15, kExitCursor = 0x16;
constexpr int kHintSetQuestion = 7;
constexpr std::size_t kReturnWord = blockIndex(0x1E30870);   // the return word of screen 0x19: 2 returns to the status report
constexpr std::uint32_t kReturnToStatus = 2;
constexpr int kScreenStatusReport = 0x14, kScreenCarousel = 0x15;
constexpr std::uint32_t kStatusPrelude = kPreludeHelpStrip, kCarouselPrelude = kPreludeProfileAndHelp, kCarouselCardItem = 4;

// The card has the game's folder: a save is in it, or it was made with none in it (D1642). No store lent: no folder.
bool folderOnCard(MenuKit& kit) {
  const career::SaveStore* store = kit.context().store;
  return store != nullptr && store->hasFolder();
}

// State 0x13: "SAVE COMPLETE." with its sweeping line; the decision button ends the step. 1 when it does.
int complete(MenuKit& kit, Local& local, bool& fill) {
  setTextId(kit, kTextDone, kSavedText);
  hintSet(kit, kHintDone, kHintSetDone);
  if (local.busy == 0) local.busy = 3;
  fill = local.body == 1;
  card::centredText(kit, kit::ext::u1b::bufferText(kit.context().frame, kSaveCompleteText), 0x6D, kDoneWidth, kDoneColour, kDoneText);
  card::sweepingLine(kit, local.line, kDoneGauge, kDoneColourA, kDoneColourB, kDoneLine);
  if (kit.listConfirm(kDoneDecide, 0) == 0) return 0;
  local.ticks = -1;
  local.memory = static_cast<std::int16_t>(local.selected);
  local.remembered = local.selected;
  local.state = 0;
  return 1;
}

// The YES / NO question (`0x2AA908`), its hint set and its text with the sweeping line, as states 6 and 0x11 draw them: the answer (1 YES, 0 NO, -1 undecided).
int question(MenuKit& kit, Local& local, const QuestionSites& sites, std::uint32_t words) {
  const int answer = card::yesNo(kit, local.dialogStep, local.dialogAnswer, 0);
  hintSet(kit, sites.hint, kHintSetQuestion);
  card::centredText(kit, kit::ext::u1b::bufferText(kit.context().frame, words), 0x6D, sites.width, sites.colour, sites.text);
  card::sweepingLine(kit, local.line, sites.gauge, sites.lineColourA, sites.lineColourB, sites.line);
  return answer;
}

// State 6 (`0x2AE25C`): "OVERWRITE DATA?" for a file that holds a career. YES saves (state 7), NO asks "EXIT WITHOUT SAVING?".
void overwrite(MenuKit& kit, Local& local) {
  const int answer = question(kit, local, kOverwriteSites, kOverwriteWords);
  if (answer == 1) {
    local.line = 0;
    local.state = 7;
    local.overwriteAsked = 0;
  } else if (answer == 0) {
    local.busy = 3;
    local.state = 0x11;
    local.line = 0;
    local.dialogStep = 0;
    local.overwriteAsked = 0;
  } else {
    card::questionLine(kit, local.overwriteAsked, kOverwriteSites.firstText, kOverwriteFirst, kOverwriteSites.cursorText, kOverwriteCursor);
  }
}

// State 0x11 (`0x2AE4C8`): "EXIT WITHOUT SAVING?". YES leaves (state 0x12), NO lists the card again (state 3). True when the full-screen fill is drawn (while the file list is).
bool exitQuestion(MenuKit& kit, Local& local) {
  const bool fill = local.body == 1;
  if (local.busy == 0) local.busy = 3;   // (the game sets these between the hint and the text: no call sees them)
  if (local.busy == 1) local.busy = 4;
  const int answer = question(kit, local, kExitSites, kExitWords);
  if (answer == 1) {
    local.exitAsked = 0;
    local.state = 0x12;
  } else if (answer == 0) {
    local.busy = 0;
    local.state = 3;
    local.body = 0;
    local.exitAsked = 0;
  } else {
    card::questionLine(kit, local.exitAsked, kExitSites.firstText, kExitFirst, kExitSites.cursorText, kExitCursor);
  }
  return fill;
}

// State 0x12 (`0x2AE698`): left without saving; the chosen file is remembered for the next visit. Returns 2.
int leave(Local& local) {
  if (local.busy == 0) local.busy = 3;
  local.ticks = -1;
  local.body = 0;
  local.memory = static_cast<std::int16_t>(local.selected);
  local.remembered = static_cast<std::int16_t>(local.selected);
  local.state = 0;
  return 2;
}

// State 0: the layout block, the wait text and the hint; the step goes on into state 1 in the same tick.
void setUp(MenuKit& kit, Local& local) {
  kit.word(word::kPrelude) = kPreludeHelpStrip;
  kit.layoutBlock(kLayout, kit.state().outside[outside_word::kLayoutCard]);
  setTextId(kit, kTextSetup, kWaitText);
  hintSet(kit, kHintSetup, 0);
  local.state = 1;
}

// State 1: the card's UI reads the card; on its 1 the remembered file is selected and the step waits (state 2).
void readCardUi(MenuKit& kit, Local& local) {
  if (card::cardUi(kit, local.ui, local.header, local.directory) == 1) {
    local.busy = 1;
    local.memory = static_cast<std::int16_t>(local.remembered);
    local.selected = local.memory;
    kit.word(word::kSelH) = 0;
    local.answer = 0;
    local.ticks = 0;
    kit.word(word::kSelV) = static_cast<std::uint32_t>(local.remembered);
    for (card::SlotSummary& slot : local.directory) slot.used = 0;   // the first byte of each slot of the buffer is cleared
    // (the game then resets the 3D scene state: the camera block and the light set, unlogged words outside the menu block)
    local.step = 0;
    local.state = 2;
  }
  local.body = 0;
}

// The state's own work, one tick. False when the state is not ported (`unported` is set); `result` and `fill` are the step's result and whether the full-screen fill is drawn.
bool runState(MenuKit& kit, Local& local, bool& unported, int& result, bool& fill) {
  switch (local.state) {
    case 0:
      setUp(kit, local);
      [[fallthrough]];
    case 1:
      readCardUi(kit, local);
      break;
    case 2:
      local.body = 0;
      setTextId(kit, kTextWait, kWaitText);
      hintSet(kit, kHintWait, 0);
      if (local.answer == 1 && local.header.result == 0) local.state = 3;
      break;
    case 3:
      setTextId(kit, kTextList, kWaitText);
      listing(kit, local, unported);
      break;
    case 4:
      setTextId(kit, kTextRead, kWaitText);
      reading(kit, local, unported);
      break;
    case 5:
      local.body = 1;
      choosing(kit, local, unported);
      break;
    case 6:
      fill = true;
      overwrite(kit, local);
      break;
    case 7:
      fill = true;
      setTextId(kit, kTextSaving, kWorkingText);
      saving(kit, local, unported);
      break;
    case 8:
      fill = true;
      setTextId(kit, kTextSaved, kSavedText);
      hintSet(kit, kHintSaved, kHintSetDone);
      local.line = 0;
      local.state = 0x13;
      break;
    case 9:
      hintSet(kit, kHintCreate, 7);
      createQuestion(kit, local, unported);
      break;
    case 10:
      setTextId(kit, kTextCreating, kWorkingText);
      creating(kit, local, unported);
      break;
    case 0x10:   // the create question's NO: another card is asked for
      fill = true;
      setTextId(kit, kTextAnother, kAnotherText);
      hintSet(kit, kHintAnother, kHintSetDone);
      local.body = 0;
      anotherCard(kit, local, unported);
      break;
    case 0x11:
      fill = exitQuestion(kit, local);
      break;
    case 0x12:
      result = leave(local);
      break;
    case 0x13:
      result = complete(kit, local, fill);
      break;
    default:   // 0xB to 0xF and 0x14 the card's errors (decision 8): not ported
      unported = true;
      return false;
  }
  return true;
}

// The card poll while the busy word allows it, and what its answer does to the step. `unported` is set when the poll is not ported.
void pollCard(MenuKit& kit, Local& local, bool& unported) {
  if (local.busy < 2 || local.busy == 4) {
    poll(kit, local, unported);
    if (unported) return;
    if (local.answer != 0) {
      if (local.state - 0x11u < 3u) local.busy = 3;
      else if (static_cast<std::uint32_t>(local.answer + 2) < 2u) {   // the poll's failures: the "card was removed" message (state 0x14, not ported)
        local.busy = 3;
        local.state = 0x14;
        local.dialogStep = 0;
      }
    }
  }
}

// The title with its two sweeping lines, drawn when the card's header holds files.
void drawTitle(MenuKit& kit, const Local& local) {
  if (local.header.count != 0 && local.header.result + 1 < 2) {
    kit.text(kTitleText, 0, 0xE, 0x27, exeText(kTitleAddress), kit.colour(kTitleColour, kColourText));
    const std::uint32_t a = kit.colour(kLineColourA, kColourLine);
    const std::uint32_t b = kit.colour(kLineColourB, kColourLine);
    gradientLine(kit, kLineA, 8, 0x37, 0xD2, 0x38, a, b, 0xFFFFFF);
    gradientLine(kit, kLineB, 0xD2, 0x37, 0x136, 0x38, kit.colour(kLineColourC, kColourLine), 0, 0xFFFFFF);
  }
}

}  // namespace

int machine(MenuKit& kit, Local& local, std::uint32_t stackRect, bool& unported) {
  if (local.initialised == 0) {   // the data section starts `busy` at 3 and `ticks` at -1; the folder is there when the card has it (the store's: a career in it, or made empty)
    local.initialised = 1;
    local.busy = kInitialBusy;
    local.ticks = -1;
    local.folder = folderOnCard(kit) ? 1u : 0u;
  }
  int result = 0;
  bool fill = false;
  ++local.ticks;
  if (static_cast<std::int16_t>(local.memory) != local.selected) local.ticks = 0;   // (the game compares the halfword with the word)
  local.memory = static_cast<std::int16_t>(local.selected);
  if (!runState(kit, local, unported, result, fill)) return -1;
  if (unported) return -1;
  pollCard(kit, local, unported);
  if (unported) return -1;
  drawTitle(kit, local);
  if (fill) kit.fill(kFill, stackRect, 0, 0, 0x280, 0x1C0, kRectColour, 0xFFFFFF, 1);
  if (local.body == 1) {
    card::drawFileList(kit, local.header, local.directory, local.selected, local.ticks, false);
    card::saveSlotsScene(kit, kScene, local.header, local.directory, local.selected, local.ticks, local.angle);
  }
  return result;
}

}  // namespace memory_card

namespace {

// One tick of the save step on the memory card screen's pool (row `row`); `stackRect` is the address of its stack rectangle under this caller.
SaveStepTick tickSaveStep(MenuKit& kit, std::size_t row, std::uint32_t stackRect) {
  SaveStepTick tick;
  memory_card::Local local = readPool<memory_card::Local>(kit.state(), row);
  tick.result = memory_card::machine(kit, local, stackRect, tick.unported);
  tick.state = local.state;
  writePool(kit.state(), row, local);
  return tick;
}

}  // namespace

SaveStepTick runSaveStep(MenuKit& kit) {
  const int row = findScreenByName("memory_card");
  if (row < 0) {
    SaveStepTick tick;
    tick.unported = true;
    return tick;
  }
  return tickSaveStep(kit, static_cast<std::size_t>(row), memory_card::kStackRectUnderNames);
}

// Screen 0x19, the dispatcher's case (`0x250244` to `0x250318`): the save step, then on its 1 (saved) or 2 (left without saving) the status report when the return word is 2, else the mode carousel on its card
// item, and the page's layout block. (The game also copies the word `0x335000` to `0x335004`: unlogged, outside the menu block, not modelled.)
MenuResult stepMemoryCard(MenuKit& kit, std::size_t row) {
  using namespace memory_card;
  const SaveStepTick tick = tickSaveStep(kit, row, kStackRectUnderDispatcher);
  if (tick.unported) return unportedScreen(3, 25, tick.state);
  if (tick.result != 1 && tick.result != 2) return MenuResult{};
  const bool saved = tick.result == 1;
  std::uint32_t& back = kit.word(kReturnWord);
  if (back == kReturnToStatus) {
    kit.enterScreen(saved ? kEnterStatusOnSaved : kEnterStatusOnLeft, kScreenStatusReport, -1, 1);
    kit.word(word::kPrelude) = kStatusPrelude;
    if (saved) back = 0;
  } else {
    kit.enterScreen(saved ? kEnterCarouselOnSaved : kEnterCarouselOnLeft, kScreenCarousel, -1, 1);
    kit.word(word::kPrelude) = kCarouselPrelude;
    kit.word(word::kSelH) = kCarouselCardItem;
  }
  kit.layoutBlock(saved ? kLayoutOnSaved : kLayoutOnLeft, kit.state().outside[outside_word::kLayoutPage]);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
