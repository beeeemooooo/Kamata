// The save step's sub-steps (docs/behaviour/menus/memory_card.md): the card poll, the listing, the create question, the folder's creation, the read, the file choice and the slot save, each one of the game's functions.
// The branches for a card that is missing, unformatted, full, of the first console or failing are listed with the address that guards them and not ported (K8 plan decision 8): they set `unported`.
#include "career/icon_set.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/memory_card/memory_card_internal.h"

namespace kamata::ui::menu::memory_card {

namespace {

using card::setTextId;
namespace u1b = kit::ext::u1b;
using Arg = u1b::FormatArg;

// ---- Sites (the trace's return addresses; those no walk reaches are the `jal` address plus 8 read from the executable) -------------------------------------------------------------------------------------------------
constexpr Site kPollInfo = 0x2AB2B8;                                                         // `0x2AB268`
constexpr Site kListHint = 0x2AB454, kList = 0x2AB4B8;                                       // `0x2AB420`
constexpr Site kAskTextA = 0x2AD4B0, kAskWidthA = 0x2AD47C, kAskColourA = 0x2AD498;          // `0x2AD388`
constexpr Site kAskTextB = 0x2AD540, kAskWidthB = 0x2AD510, kAskColourB = 0x2AD528;
constexpr Site kAskGauge = 0x2AD55C, kAskLineA = 0x2AD57C, kAskLineB = 0x2AD588, kAskLine = 0x2AD5AC;
constexpr Site kAskTextId = 0x2AE210;                                                        // a tail call: the caller's site
constexpr Site kCreate = 0x2AD730, kCreateWrite = 0x2AD7E0;                                  // `0x2AD6A8`
constexpr Site kSpinColour = 0x2ADB88, kSpinText = 0x2ADBA0;
constexpr Site kWarnTextA = 0x2ADC28, kWarnWidthA = 0x2ADBF8, kWarnColourA = 0x2ADC10;
constexpr Site kWarnTextB = 0x2ADCA8, kWarnWidthB = 0x2ADC78, kWarnColourB = 0x2ADC90;
constexpr Site kWarnGauge = 0x2ADCC4, kWarnLineA = 0x2ADCE4, kWarnLineB = 0x2ADCF0, kWarnLine = 0x2ADD14;
constexpr Site kCreateHint = 0x2AE228;                                                       // a tail call: the caller's site
constexpr Site kReadHint = 0x2AB780, kReadOuter = 0x2AB7E0, kReadInner = 0x2A954C, kReadText = 0x2AB818, kReadHint2 = 0x2AB820;   // `0x2AB750`
constexpr Site kSlotSave = 0x2AE404;                                                         // the call of `0x2ABC18` in the machine
constexpr Site kSaveHint = 0x2ABC50, kSaveRemove = 0x2ABD78, kSaveWrite = 0x2ABF78;          // `0x2ABC18`
constexpr Site kSaveIconRemove = 0x2ABE48, kSaveIconWrite = 0x2ABEE4;                        // `0x2ABC18`, the icon set's rewrite (states 3 and 4)
constexpr Site kSaveSpinColour = 0x2AC2AC, kSaveSpinText = 0x2AC2C4, kSaveGauge = 0x2AC2E0, kSaveLineA = 0x2AC300, kSaveLineB = 0x2AC30C, kSaveLine = 0x2AC330, kSaveHint2 = 0x2AC338;
constexpr Site kAnotherWidth = 0x2ADDDC, kAnotherColour = 0x2ADDF8, kAnotherText = 0x2ADE10;                 // `0x2ADD58`
constexpr Site kAnotherGauge = 0x2ADE2C, kAnotherLineA = 0x2ADE4C, kAnotherLineB = 0x2ADE58, kAnotherLine = 0x2ADE7C, kAnotherInfo = 0x2ADE8C, kAnotherDecide = 0x2ADEA0;

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Texts the code copies from the executable into the shared buffer before it draws them (a format record without arguments, `u1b::bufferText`): the create question's two lines, the "do not turn the power off" lines.
constexpr std::uint32_t kAskWordsA = 0x32FA88, kAskWordsB = 0x32FAB8;
constexpr std::uint32_t kAnotherWords = 0x32FB08;   // state 0x10's message (the request for another card)
constexpr std::int32_t kNoCardBelow = -10;          // a card result below this: no card in the slot
constexpr std::uint32_t kWarnWordsA = 0x32FA30, kWarnWordsB = 0x32FA50;
constexpr std::uint32_t kSpinner = 0x3345B8;                              // the four characters of the turning mark
constexpr std::uint32_t kCreatingFormat = 0x32FAD8, kSavingFormat = 0x32F8B0;
constexpr std::uint32_t kAskTextFirst = 0x1C, kAskTextAnswer = 0x1D;
constexpr std::uint32_t kReadTextId = 0x21;

std::size_t slotOf(std::int32_t selected) { return static_cast<std::size_t>(selected) < 3 ? static_cast<std::size_t>(selected) : 0; }

// The turning mark's character for the tick (`0x3345B8[(ticks / 4) % 4]`, C's division).
std::int32_t spinnerOf(MenuKit& kit, std::int32_t ticks) { return static_cast<std::int32_t>(kit.exeByte(kSpinner + static_cast<std::uint32_t>((ticks / 4) % 4))); }

}  // namespace

void poll(MenuKit& kit, Local& local, bool& unported) {
  local.answer = 0;
  if (local.pollPhase == 0) {
    local.pollRetries = 0;
    local.pollPhase = 1;
  } else if (local.pollPhase != 1) {
    return;
  }
  const std::int32_t answer = card::info(kit, kPollInfo, local.header, local.info);
  if (local.busy != 4) local.busy = 1;
  if (answer == 0) return;
  if (answer != 1) {   // a failed info: counted, and after four the cue 0x235 and the error state 0x14 (`0x2AB3E4`): not ported
    if (++local.pollRetries > 3) unported = true;
    return;
  }
  local.pollRetries = 0;
  if (local.busy != 4) {
    if (local.header.type == 1 || local.header.type == 3) {   // the first console's card (state 0xF): not ported
      unported = true;
      return;
    }
    if (local.header.result == -1) {   // a card that was changed: the listing again
      local.state = 3;
      local.busy = 0;
      local.step = 0;
      local.pollPhase = 0;
      local.answer = 1;
      return;
    }
    if (local.header.result != 0) {
      if (local.header.result > -11 && local.header.result != -2) {   // the game returns 1 and keeps polling in the same phase
        local.answer = 1;
        return;
      }
      unported = true;   // unformatted (state 0xB) or no card (state 0xE): not ported
      return;
    }
  }
  local.pollPhase = 0;
  local.busy = 0;
  local.answer = 1;
}

void listing(MenuKit& kit, Local& local, bool& unported) {
  if (local.step != 2) hintSet(kit, kListHint, 0);
  if (local.step != 1) {
    if (local.step > 1) {   // the listing's failure message (step 2, after the cue at `0x2AB528`): not ported
      unported = true;
      return;
    }
    local.step = 1;
    local.listRetries = 0;
  }
  if (local.busy != 0 && local.busy != 2) return;
  const std::int32_t answer = card::list(kit, kList, local.header, local.folder != 0);
  local.busy = 2;
  if (answer == 0) return;
  if (answer != 1) {   // a failed listing, counted (four, then the failure message): not reached by the model
    if (++local.listRetries > 3) unported = true;
    return;
  }
  if (local.header.count == 0) {   // no folder: the create question
    local.state = 9;
    local.line = 0;
    local.dialogStep = 0;
  } else {
    local.state = 4;
    local.ticks = 0;
  }
  local.step = 0;
  local.busy = 0;
}

void createQuestion(MenuKit& kit, Local& local, bool& unported) {
  if (local.step == 0) {
    if (local.header.free < card::kFreeNeeded) {   // a card too full for the folder (state 0xD): not ported
      unported = true;
      return;
    }
    local.step = 1;
    return;
  }
  if (local.step != 1) return;
  const int answer = card::yesNo(kit, local.dialogStep, local.dialogAnswer, 0);
  card::centredText(kit, u1b::bufferText(kit.context().frame, kAskWordsA), 0x59, kAskWidthA, kAskColourA, kAskTextA);
  card::centredText(kit, u1b::bufferText(kit.context().frame, kAskWordsB), 0x6D, kAskWidthB, kAskColourB, kAskTextB);
  card::sweepingLine(kit, local.line, kAskGauge, kAskLineA, kAskLineB, kAskLine);
  if (answer == 0) {   // NO: another card is asked for (state 0x10)
    local.line = 0;
    local.state = 0x10;
    local.step = 0;
    local.createAsked = 0;
    return;
  }
  if (answer != 1) {   // the information line: the question's first text while the cursor is on NO, then the text of the word under the cursor
    card::questionLine(kit, local.createAsked, kAskTextId, kAskTextFirst, kAskTextId, kAskTextAnswer);
    return;
  }
  local.line = 0;
  local.step = 0;
  local.createAsked = 0;
  local.state = local.header.free < card::kFreeNeeded ? 0xDu : 10u;
}

void creating(MenuKit& kit, Local& local, bool& unported) {
  switch (local.step) {
    case 0:
      local.createRetries = 0;
      local.ticks = 0;
      for (card::SlotSummary& slot : local.directory) slot.used = 0;   // the three slots' first bytes in the buffer: the data file is written empty
      local.step = 1;
      [[fallthrough]];
    case 1:
      if (local.busy != 1) {
        const std::int32_t made = card::createFolder(kit, kCreate, local.header, local.folderMaking, local.info, local.write);
        local.busy = 2;
        if (made == 1) {
          local.step = 2;
          local.createRetries = 0;
          local.folder = 1;
          // The card keeps the folder from here on, whether or not the player goes on to save (D1642). A store that refuses it (the disk, or a career file that cannot be read) does not stop the visit: the game's failure
          // of the creation (the cue 0x235 and its message, D2040) is not ported, so the visit goes on as a card that made the folder and the store says why in the host's log. The slot save's own refusal still ends Unported.
          if (career::SaveStore* store = kit.context().store; store != nullptr) (void)store->createFolder();
        } else if (made != 0 && ++local.createRetries > 3) {   // counted, and after four the cue 0x235 and the failure message (`0x2AD76C`): not ported
          unported = true;
          return;
        }
      }
      break;
    case 2:   // the buffer's checksum (`0x2AB230`) into its first eight bytes: the store's codec computes it
      local.step = 3;
      [[fallthrough]];
    case 3: {
      const std::int32_t written = card::writeFile(kit, kCreateWrite, local.header, local.fileWrite, local.write, local.read);
      if (written == 1) {   // the data file is there, all zero: three empty slots (nothing for the store to keep)
        local.busy = 0;
        local.state = 3;
        local.step = 0;
      } else if (written != 0 && ++local.createRetries > 3) {   // counted, and after four the cue and the failure message (`0x2AD81C`): not ported
        unported = true;
        return;
      }
      break;
    }
    default:   // 4 the folder's removal after a failure, 5 the failure message: not ported
      unported = true;
      return;
  }
  view::MenuCallFrame& frame = kit.context().frame;
  kit.text(kSpinText, 8, 200, 0x45, u1b::bufferText(frame, kCreatingFormat, {Arg::number(spinnerOf(kit, local.ticks))}), kit.colour(kSpinColour, 0xFB));
  card::centredText(kit, u1b::bufferText(frame, kWarnWordsA), 0x59, kWarnWidthA, kWarnColourA, kWarnTextA);
  card::centredText(kit, u1b::bufferText(frame, kWarnWordsB), 0x6D, kWarnWidthB, kWarnColourB, kWarnTextB);
  card::sweepingLine(kit, local.line, kWarnGauge, kWarnLineA, kWarnLineB, kWarnLine);
  hintSet(kit, kCreateHint, 0);
}

void reading(MenuKit& kit, Local& local, bool& unported) {
  if (local.step != 2) hintSet(kit, kReadHint, 0);
  if (local.step != 1) {
    if (local.step > 1) {   // "DATA ERROR" or the card's failure with its exit question (step 2): not ported
      unported = true;
      return;
    }
    local.step = 1;
    local.readRetries = 0;
    local.readFlag = 0;
  }
  if (local.busy == 1) return;
  const std::int32_t answer = card::readFile(kit, kReadOuter, kReadInner, local.header, local.read, local.directory);
  local.busy = 2;
  if (answer == 0) return;
  if (answer == 1) {
    setTextId(kit, kReadText, kReadTextId);
    hintSet(kit, kReadHint2, 2);
    local.busy = 0;
    local.state = 5;
    local.step = 0;
    local.readRetries = 0;
    return;
  }
  if (answer == card::kResultChecksum) local.readFlag = 0;
  if (++local.readRetries > 3) unported = true;   // the cue 0x235 and the error message (`0x2AB858`): not ported
}

void choosing(MenuKit& kit, Local& local, bool& unported) {
  (void)unported;
  const int answer = card::pickFile(kit, local.pick, local.header, {.ticks = local.ticks, .mode = 1, .port = 0, .otherMode = false}, local.selected);
  if (answer == -2) {   // the cancel button: "EXIT WITHOUT SAVING?" (state 0x11)
    if (local.busy == 0) local.busy = 3;
    local.line = 0;
    local.state = 0x11;
    local.dialogStep = 0;
    local.step = 0;
    return;
  }
  if (answer != -1) return;
  local.memory = static_cast<std::int16_t>(local.selected);
  local.remembered = local.selected;
  if (local.directory[slotOf(local.remembered)].used == 0) {
    local.state = 7;   // an empty file: saved at once
  } else {
    local.state = 6;   // a file with a career: "OVERWRITE DATA?"
    local.dialogStep = 0;
  }
  local.line = 0;
  local.step = 0;
}

void anotherCard(MenuKit& kit, Local& local, bool& unported) {
  card::centredText(kit, u1b::bufferText(kit.context().frame, kAnotherWords), 0x6D, kAnotherWidth, kAnotherColour, kAnotherText);
  card::sweepingLine(kit, local.line, kAnotherGauge, kAnotherLineA, kAnotherLineB, kAnotherLine);
  const std::int32_t answer = card::info(kit, kAnotherInfo, local.header, local.info);   // the card is asked every tick (the bottom's poll is off: busy 2)
  local.busy = 2;
  if (kit.listConfirm(kAnotherDecide, 0) != 0) {
    local.anotherConfirmed = 1;
    return;
  }
  // (The game also clears a word of its own, `0x3345D8`, at each change below; nothing in the save step reads it.)
  if (local.anotherConfirmed == 1) {   // decided: once the card has answered, "EXIT WITHOUT SAVING?"
    if (answer == 0) return;
    local.busy = 3;
    local.state = 0x11;
    local.anotherConfirmed = 0;
    local.anotherRemoved = 0;
    local.line = 0;
    local.dialogStep = 0;
    return;
  }
  if (answer == 0) return;
  if (answer != 1) {   // the card's failure: the cue 0x235 and the "card pulled" state 0x14 (`0x2ADF90`): not ported
    unported = true;
    return;
  }
  if (local.anotherRemoved != 1) {   // the card is taken out: remembered
    if (local.header.result < kNoCardBelow) local.anotherRemoved = 1;
    return;
  }
  if (local.header.type == 1 || local.header.type == 3) {   // a card of the first console put in (state 0xF): not ported
    unported = true;
    return;
  }
  if (local.header.result == 0 || local.header.result == -1) {   // another card put in: listed
    local.state = 3;
    local.anotherConfirmed = 0;
    local.anotherRemoved = 0;
    local.busy = 0;
    return;
  }
  if (local.header.result == -2) unported = true;   // an unformatted card put in (state 0xB): not ported
}

void saving(MenuKit& kit, Local& local, bool& unported) {
  const std::size_t packet = card::noteOpen(kit, kSlotSave, card::kSaveSlot);
  std::int32_t returned = 0;
  if (local.step != 7) hintSet(kit, kSaveHint, 0);
  switch (local.step) {
    case 0:   // the file's name; the slot is backed up and the record copied into the buffer's slot (the list shows it from here)
      local.ticks = 0;
      local.directory[slotOf(local.remembered)] = card::summaryOf(kit.record());
      local.slotRetries = 0;
      local.step = 1;
      [[fallthrough]];
    case 1: {
      if (local.busy == 1) {   // the card is being polled: the step returns at once, nothing drawn
        card::noteClose(kit, packet, 0, local.header);
        return;
      }
      returned = card::removeFile(kit, kSaveRemove, local.header);
      local.busy = 2;
      if (returned == 1) {
        local.step = 2;
        local.slotRetries = 0;
      } else if (returned != 0 && ++local.slotRetries > 3) {   // the cue 0x235 and "SAVE FAILED." (step 7): not ported
        unported = true;
      }
      break;
    }
    case 2: {
      // The icon set follows the career's progress against the data file's icon flag (0x69D0, from the store): when the set changes (`career::iconSetChanges`) the flag is flipped and the four icon files rewritten
      // (steps 3 and 4), else the data file is written at once. The store moves the flag itself when the career is saved (step 6).
      const career::SaveStore* store = kit.context().store;
      const std::uint8_t flag = store != nullptr ? store->iconSetFlag() : 0;
      if (career::iconSetChanges(kit.record().gp_progress, flag)) {
        local.step = 3;
        local.iconFile = 0;
      } else {
        local.step = 5;
      }
      break;
    }
    case 3: {   // the folder's first icon file removed (`0x2ABE34`: its name put together, `0x2A92E0` at `0x2ABE48`)
      returned = card::removeFile(kit, kSaveIconRemove, local.header);
      if (returned == 1) {
        local.step = 4;
        local.slotRetries = 0;
      } else if (returned != 0 && ++local.slotRetries > 3) {   // the cue 0x235 and "SAVE FAILED." (step 7): not ported
        unported = true;
      }
      break;
    }
    case 4: {   // the four icon files written, one after the other (`0x2A9030` at `0x2ABEE4`)
      returned = card::writeIcon(kit, kSaveIconWrite, local.header, local.write);
      if (returned == 1) {
        local.slotRetries = 0;
        if (++local.iconFile >= card::kIconFiles) local.step = 5;
      } else if (returned != 0 && ++local.slotRetries > 3) {
        unported = true;
      }
      break;
    }
    case 5:   // the buffer's checksum into its first eight bytes: the store's codec computes it
      local.step = 6;
      [[fallthrough]];
    case 6: {
      returned = card::writeFile(kit, kSaveWrite, local.header, local.fileWrite, local.write, local.read);
      if (returned == 1) {   // the data file is written and read back: the career is in the store's slot
        // A run with no store lent (the host's pictures without `--save`) is a working card that keeps nothing (D1643).
        career::SaveStore* store = kit.context().store;
        if (store != nullptr && !store->save(slotOf(local.remembered), kit.record()).ok()) {
          unported = true;   // the store refused: the game's read-back would fail and "SAVE FAILED." follow (not ported)
          break;
        }
        local.busy = 0;
        local.state = 8;
        local.step = 0;
      } else if (returned != 0 && ++local.slotRetries > 3) {   // counted, and after four the cue 0x235 and "SAVE FAILED." (`0x2ABFB8`): not ported
        unported = true;
      }
      break;
    }
    default:   // 7 "SAVE FAILED.": not ported
      unported = true;
      break;
  }
  card::noteClose(kit, packet, returned, local.header);
  if (unported || local.step == 7) return;
  view::MenuCallFrame& frame = kit.context().frame;
  kit.text(kSaveSpinText, 8, 200, 0x6D, u1b::bufferText(frame, kSavingFormat, {Arg::number(spinnerOf(kit, local.ticks))}), kit.colour(kSaveSpinColour, 0xFB));
  card::sweepingLine(kit, local.line, kSaveGauge, kSaveLineA, kSaveLineB, kSaveLine);
  hintSet(kit, kSaveHint2, 0);
}

}  // namespace kamata::ui::menu::memory_card
