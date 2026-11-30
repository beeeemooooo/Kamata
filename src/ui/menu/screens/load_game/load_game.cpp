#include "ui/menu/screens/load_game/load_game.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/resource_load.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/load_game/load_game_internal.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace {

using namespace load_game;
using view::MenuPrimitive;

// ---- Sites (the trace's return addresses; the ones no walk reaches are the `jal` address plus 8 read from the disassembly and are not proved) ------------------------------------------------------------------------
// State 0 (the card UI's loader `0x2A9AF8` and the file choice `0x2AA668` are in kit/ext/card_menu.cpp).
constexpr Site kLayout = 0x2B054C, kTextSetup = 0x2B0554, kHintSetup = 0x2B055C;
// States 1 to 4.
constexpr Site kTextWait = 0x2B0580, kHintWait = 0x2B0588, kTextList = 0x2B0610, kTextRead = 0x2B0644;
constexpr Site kHintList = 0x2AEDC8, kList = 0x2AEE28;                                                           // `0x2AED90`
constexpr Site kHintRead = 0x2AF18C, kReadOuter = 0x2AF1E8, kReadInner = 0x2A954C, kTextRead30 = 0x2AF24C, kHintRead2 = 0x2AF254, kCueReadRetry = 0x2AF2A4;   // `0x2AF158`
constexpr Site kInfo = 0x2AEC78;                                                                                  // `0x2AEC30` (its retry cue at 0x2AED5C belongs to the unported error branch)
constexpr Site kTextEmpty = 0x2AF640;                                                                             // `0x2AF568`
// State 12.
constexpr Site kTextDone = 0x2B0A1C, kHintDone = 0x2B0A24, kDoneWidth = 0x2B0A7C, kDoneColour = 0x2B0A98, kDoneText = 0x2B0AB0, kDoneGauge = 0x2B0ACC, kDoneColourA = 0x2B0AEC, kDoneColourB = 0x2B0AF8;
constexpr Site kDoneLine = 0x2B0B1C, kDoneDecide = 0x2B0B24, kTextClear = 0x2B0B90;
// State 10 ("EXIT WITHOUT LOADING?", from the cancel button; disassembly, not walked): the hint, the text's width, colour and draw, the sweeping line's four calls, the information line's two texts.
constexpr Site kExitHint = 0x2B0758, kExitWidth = 0x2B0800, kExitColour = 0x2B081C, kExitText = 0x2B0834, kExitGauge = 0x2B0850, kExitColourA = 0x2B0870, kExitColourB = 0x2B087C, kExitLine = 0x2B08A0;
constexpr Site kExitFirstText = 0x2B0968, kExitCursorText = 0x2B0950;
// State 9 (no data on the card; disassembly, not walked): the information line's text and the hint set (in the machine), then `0x2AFAF8`'s width, colour, text, the sweeping line's four calls and the decision.
constexpr Site kNoDataTextId = 0x2B06E0, kNoDataHint = 0x2B06E8;
constexpr Site kNoDataWidth = 0x2AFB7C, kNoDataColour = 0x2AFB98, kNoDataDraw = 0x2AFBB0, kNoDataGauge = 0x2AFBCC, kNoDataColourA = 0x2AFBEC, kNoDataColourB = 0x2AFBF8, kNoDataLine = 0x2AFC1C, kNoDataDecide = 0x2AFC24;
// The dispatcher's inline range for screen 0C (`0x24F280` to `0x24F330`).
constexpr Site kEnterStatus = 0x24F2A8, kLayoutStatus = 0x24F2B4;
constexpr Site kEnterMainMenu = 0x24F300, kLayoutMainMenu = 0x24F310;   // result 2 (cancelled): back to the main menu

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kInfoWaitText = 0x3E, kChooseText = 0x30, kEmptyText = 0x20, kDoneTextId = 0x31;
constexpr std::uint32_t kCueDataError = 0x235;
constexpr std::uint32_t kReadFailsBeforeError = 4;
constexpr std::uint32_t kScreenStatusReport = 0x14, kGroupStatusReport = 3;
constexpr std::uint32_t kStateExitQuestion = 10, kStateCancelled = 0xB, kStateListing = 2;
constexpr std::uint32_t kExitWords = 0x32FC08;   // "EXIT WITHOUT LOADING?", copied into the shared buffer before it is drawn
constexpr std::uint32_t kExitFirst = 0x18, kExitCursor = 0x19;   // the information line's texts (the other mode's are 0x47 and 0x48)
constexpr int kHintSetQuestion = 7, kHintSetMessage = 0xB, kScreenMainMenu = 4, kGroupMenus = 2;
constexpr std::uint32_t kStateNoData = 9, kNoDataInfoText = 0x1B;   // the information line's text id for the empty card (the other mode's is 0x4B)
constexpr std::uint32_t kNoDataWords = 0x32FCA8;                // "NO SAVE DATA FOR "RIDGE RACER V" FOUND.", copied into the shared buffer before it is drawn
constexpr std::uint32_t kLoadCompleteLabel = 0x2B0A24;   // where the code starts to store the text "LOAD COMPLETE." in the shared buffer: the label's own address (`bufferLabel`)
constexpr std::uint32_t kPanelCounterMax = 0x24;
constexpr std::uint32_t kInitialBusy = 3;

// A text the code builds in the game's shared buffer from immediates, named by the address the stores start at and the run's number (the test module reads it from the code: `inlineLabel` with slot 0x80 + n).
constexpr std::uint32_t bufferLabel(std::uint32_t entry, std::uint32_t run) { return inlineLabel(entry, 0x80 + run); }

using card::setTextId;

// A branch of the game's code that is not ported (an error of the card, the questions, the other mode): the machine says so instead of drawing something else.
MenuResult notPorted(const Local& local) { return unportedScreen(2, 12, local.state); }

// `0x2A9AF8` (shared with the save step, kit/ext/card_menu.h): the card UI's resources are loaded, then the card records are set up. 1 when it is done.
int cardUi(MenuKit& kit, Local& local) { return card::cardUi(kit, local.ui, local.header, local.directory); }

// `0x2AEC30(record)`: the card is asked about once a tick until it has answered the same four times; 1 when it has, and the poll starts again. The branches for a card that is missing, unformatted, of the
// first console or in error are not ported (they are the states 2, 5, 6, 7 and 0xD of the machine).
int cardPoll(MenuKit& kit, Local& local, bool& unported) {
  if (local.cardPhase == 0) {
    local.cardRetries = 0;
    local.cardPhase = 1;
  } else if (local.cardPhase != 1) {
    return 0;
  }
  const int answer = card::info(kit, kInfo, local.header, local.info);
  local.busy = 1;
  if (answer == 0) return 0;
  if (answer != 1 || local.header.type == 1 || local.header.type == 3 || local.header.result == -1 || local.header.result == -2 || local.header.result < -10) {
    unported = true;   // 0x2AEC30: the answers -1 and -2, the first console's card (type 1 and 3), result -1, -2 and below -10
    return 0;
  }
  local.busy = local.header.result == 0 ? 0u : 1u;
  local.cardPhase = 0;
  return 1;
}

// `0x2AED90(record)`, state 2: the folder's listing, once the card has answered. No entries is state 9 (nothing to load: not ported).
void listing(MenuKit& kit, Local& local, bool& unported) {
  if (local.listStep != 2) hintSet(kit, kHintList, 0);
  if (local.listStep != 1) {
    if (local.listStep > 1) {   // the failure message after four bad listings (`0x2AEE9C`): not ported
      unported = true;
      return;
    }
    local.listStep = 1;
    local.listPolls = 0;
  }
  if (local.busy == 0 || local.busy == 2) {
    const int answer = card::list(kit, kList, local.header);
    local.busy = 2;
    if (answer > -3) {
      if (answer < 0) {
        unported = true;   // a listing that failed: counted, four times, then the failure message
      } else if (answer == 1) {
        local.busy = 0;
        local.listStep = 0;
        if (local.header.count == 0) {
          local.line = 0;
          local.state = kStateNoData;   // no data on the card: the message, then the exit question
        } else {
          local.ticks = 0;
          local.state = 3;
        }
      }
    }
  }
}

// `0x2AF158(record)`, state 3: the data file is read, six calls; then the file choice with the hint set 2. A file whose checksum fails is read again (four tries, then the data error message: not ported).
void reading(MenuKit& kit, Local& local, bool& unported) {
  if (local.listStep != 2) hintSet(kit, kHintRead, 0);
  if (local.listStep != 1) {
    if (local.listStep > 1) {   // the failure messages ("DATA ERROR", "LOAD FAIL.") with their own exit question: not ported
      unported = true;
      return;
    }
    local.listStep = 1;
    local.readRetries = 0;
    local.readFlag = 0;
  }
  if (local.busy == 1) return;
  const int answer = card::readFile(kit, kReadOuter, kReadInner, local.header, local.read, local.directory);
  local.busy = 2;
  if (answer < 0) {
    if (answer < -2 && answer != card::kResultChecksum) return;
    if (answer == card::kResultChecksum) local.readFlag = 0;
    if (++local.readRetries >= kReadFailsBeforeError) {
      kit.sound(kCueReadRetry, SoundFn::Cue, {static_cast<std::int32_t>(kCueDataError), 0xFFFF, 3});
      local.readRetries = 0;
      local.listStep = 2;
      local.line = 0;
    }
  } else if (answer == 1) {
    local.busy = 0;
    local.readRetries = 0;
    if (local.shown == 0) {
      local.shown = 1;
      local.panelB = 0;
    }
    setTextId(kit, kTextRead30, kChooseText);
    hintSet(kit, kHintRead2, 2);
    local.listStep = 0;
    local.state = 4;
  }
}

// `0x2AA668(ticks, 0)` (shared, kit/ext/card_menu.h): the choice among the files. -1 the file is taken, -2 the cancel button was pressed, 0 otherwise (the cursor moves, the information line follows it).
int pick(MenuKit& kit, Local& local) { return card::pickFile(kit, local.pick, local.header, local.ticks, 0, local.selected); }

// `0x2AF568`, state 4: the choice; the chosen file's slot is copied into the record (`0x1E2D160`), or the empty file's message is shown.
void choose(MenuKit& kit, Local& local, bool& unported) {
  const int answer = pick(kit, local);
  if (answer == 0) return;
  if (answer == -2) {   // the cancel button: "EXIT WITHOUT LOADING?" (state 10)
    if (local.busy == 0) local.busy = 3;
    local.line = 0;
    local.state = kStateExitQuestion;
    return;
  }
  const std::size_t slot = static_cast<std::size_t>(local.selected) < 3 ? static_cast<std::size_t>(local.selected) : 0;
  local.memory = local.selected;
  local.remembered = local.selected;
  if (local.directory[slot].used == 0) {
    local.ticks = 0;
    setTextId(kit, kTextEmpty, kEmptyText);   // an empty file was chosen: its message, and the choice stays (not reached by W7)
    return;
  }
  career::SaveStore* store = kit.context().store;
  core::Outcome<career::Record> loaded = store != nullptr ? store->load(slot) : core::Outcome<career::Record>::failure("no store");
  if (!loaded.ok()) {
    unported = true;   // the slot the buffer showed as used could not be loaded: not a case of the game's (its buffer is the file)
    return;
  }
  kit.record() = loaded.value;
  local.line = 0;
  local.state = 0xC;
  local.listStep = 0;
}

// State 9 (`0x2AFAF8`): the card holds no data for the game (an empty store): "NO SAVE DATA FOR "RIDGE RACER V" FOUND." with the sweeping line; the decision button asks the exit question (state 10).
void noData(MenuKit& kit, Local& local) {
  card::setTextId(kit, kNoDataTextId, kNoDataInfoText);
  hintSet(kit, kNoDataHint, kHintSetMessage);
  local.body = 0;
  card::centredText(kit, kit::ext::u1b::bufferText(kit.context().frame, kNoDataWords), 0x6D, kNoDataWidth, kNoDataColour, kNoDataDraw);
  card::sweepingLine(kit, local.line, kNoDataGauge, kNoDataColourA, kNoDataColourB, kNoDataLine);
  if (kit.listConfirm(kNoDataDecide, 0) == 0) return;
  local.busy = 3;
  local.state = kStateExitQuestion;
  local.line = 0;
  local.dialogStep = 0;
  local.listStep = 0;
}

// State 10 (from the file choice's cancel button): "EXIT WITHOUT LOADING?" over the question `0x2AA908` (NO first, the file list still drawn). YES leaves (state 0xB), NO lists the card again (state 2, the card
// record's type cleared so that the poll asks again). While it is undecided the information line gives the question's text, then the cursor's. True when the full-screen fill is drawn.
bool exitQuestion(MenuKit& kit, Local& local) {
  const int answer = card::yesNo(kit, local.dialogStep, local.dialogAnswer);
  hintSet(kit, kExitHint, kHintSetQuestion);
  const bool fill = local.body == 1;
  if (local.busy == 0) local.busy = 3;
  if (local.busy == 1) local.busy = 4;
  card::centredText(kit, kit::ext::u1b::bufferText(kit.context().frame, kExitWords), 0x6D, kExitWidth, kExitColour, kExitText);
  card::sweepingLine(kit, local.line, kExitGauge, kExitColourA, kExitColourB, kExitLine);
  if (answer == 1) {
    local.exitAsked = 0;
    local.state = kStateCancelled;
  } else if (answer == 0) {
    local.busy = 0;
    local.state = kStateListing;
    local.exitAsked = 0;
    local.header.type = -1;
  } else {
    card::questionLine(kit, local.exitAsked, kExitFirstText, kExitFirst, kExitCursorText, kExitCursor);
  }
  return fill;
}

// State 0xB: left without loading; the chosen file is remembered for the next visit and the machine starts over. The return is 2 (the dispatcher goes back to the main menu).
int cancelled(Local& local) {
  local.body = 0;
  if (local.busy == 0) local.busy = 3;
  local.ticks = -1;
  local.remembered = local.selected;
  local.memory = local.selected;
  local.state = 0;
  return 2;
}

// State 0xC: "LOAD COMPLETE." with the sweeping line; the decision button leaves. Returns 1 when it does.
int complete(MenuKit& kit, Local& local) {
  local.body = 1;
  if (local.busy == 0) local.busy = 3;
  setTextId(kit, kTextDone, kDoneTextId);
  hintSet(kit, kHintDone, 0xB);
  const std::uint32_t label = bufferLabel(kLoadCompleteLabel, 1);
  card::centredText(kit, label, 0x6D, kDoneWidth, kDoneColour, kDoneText);
  card::sweepingLine(kit, local.line, kDoneGauge, kDoneColourA, kDoneColourB, kDoneLine);
  if (kit.listConfirm(kDoneDecide, 0) == 0) return 0;
  local.state = 0;
  local.ticks = -1;
  local.memory = local.selected;
  local.remembered = local.selected;
  setTextId(kit, kTextClear, 0);
  return 1;
}

// The machine `0x2B03A8(0)`: one tick. `fill` says the panel draws its full-screen fill; the result is the game's return value (1: loaded, 2: cancelled), or -1 for a branch that is not ported.
int machine(MenuKit& kit, Local& local, bool& unported) {
  int result = 0;
  bool fill = false;
  if (local.initialised == 0) {   // the game's data section starts these two globals at 3 and -1 (`0x3345F4`, `0x3345F8`)
    local.initialised = 1;
    local.busy = kInitialBusy;
    local.ticks = -1;
  }
  switch (local.state) {
    case 0:
      local.shown = 0;
      if (cardUi(kit, local) == 1) {
        const std::uint32_t chosen = static_cast<std::uint32_t>(local.remembered);
        kit.word(word::kSelV) = chosen;
        local.selected = static_cast<std::int16_t>(chosen);
        local.busy = 1;
        local.answer = 0;
        local.ticks = 0;
        local.memory = static_cast<std::int16_t>(chosen);
        kit.word(word::kSelH) = 0;
        for (card::SlotSummary& slot : local.directory) slot.used = 0;   // the first byte of each slot of the buffer is cleared
        // (the game then resets the 3D scene state: the camera block and the light set, unlogged words outside the menu block)
        kit.word(word::kPrelude) = kPreludeHelpStrip;
        kit.layoutBlock(kLayout, kit.state().outside[load_game::kOutsideLayout]);
        setTextId(kit, kTextSetup, kInfoWaitText);
        hintSet(kit, kHintSetup, 0);
        local.state = 1;
      }
      local.body = 0;
      break;
    case 1:
      local.body = 0;
      local.panelA = 0;
      setTextId(kit, kTextWait, kInfoWaitText);
      hintSet(kit, kHintWait, 0);
      if (local.answer == 1 && local.header.result == 0) local.state = 2;
      break;
    case 2:
      local.body = 0;
      setTextId(kit, kTextList, kInfoWaitText);
      fill = true;
      listing(kit, local, unported);
      break;
    case 3:
      local.body = 0;
      setTextId(kit, kTextRead, kInfoWaitText);
      fill = true;
      reading(kit, local, unported);
      break;
    case 4:
      local.body = 1;
      choose(kit, local, unported);
      break;
    case kStateNoData:
      fill = true;
      noData(kit, local);
      break;
    case kStateExitQuestion:
      fill = exitQuestion(kit, local);
      break;
    case kStateCancelled:
      fill = true;
      result = cancelled(local);
      break;
    case 0xC:
      fill = true;
      result = complete(kit, local);
      break;
    default:
      unported = true;   // 5 to 8 and 0xD: the card's errors (unformatted, the first console's card, a failed read, a card in error; decision 8)
      return 0;
  }
  if (unported) return 0;
  if (local.busy < 2) {
    const int polled = cardPoll(kit, local, unported);
    if (unported) return 0;
    local.answer = polled;
    if (polled != 0 && (local.state - 10u) < 3u) local.busy = 3;
  }
  drawPanel(kit, local, fill);
  if (++local.panelA > kPanelCounterMax) local.panelA = kPanelCounterMax;
  if (++local.panelB > kPanelCounterMax) local.panelB = kPanelCounterMax;
  if (local.ticks < 0x7FFFFFFE) ++local.ticks;
  else local.ticks = 0;
  if (local.memory != local.selected) local.ticks = 0;
  local.memory = local.selected;
  return result;
}

}  // namespace

MenuResult stepLoadGame(MenuKit& kit, std::size_t row) {
  Local local = readPool<Local>(kit.state(), row);
  bool unported = false;
  const int result = machine(kit, local, unported);
  if (unported) {
    writePool(kit.state(), row, local);
    return notPorted(local);
  }
  if (result == 1) {   // the dispatcher's inline range: the status report is entered, with its layout block
    kit.enterScreen(kEnterStatus, kScreenStatusReport, kGroupStatusReport, 1);
    kit.layoutBlock(kLayoutStatus, kit.state().outside[outside_word::kLayoutIntro]);
    kit.word(word::kPrelude) = kPreludeHelpStrip;
    // (the game also stores the entry's difficulty for the race set-up and applies the record's options: unlogged words and calls outside the menu block)
  } else if (result == 2) {   // cancelled (state 0xB): the main menu, its cursor on LOAD when the record has an entry
    kit.enterScreen(kEnterMainMenu, kScreenMainMenu, kGroupMenus, 1);
    kit.word(word::kPrelude) = kPreludeNone;
    kit.layoutBlock(kLayoutMainMenu, kit.state().outside[outside_word::kLayoutPage]);
    kit.word(word::kSelV) = entryExists(kit.record()) ? 1u : 0u;
  }
  writePool(kit.state(), row, local);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
