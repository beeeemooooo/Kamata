#include "ui/menu/screens/new_entry_names/new_entry_names.h"

#include <array>

#include "ui/menu/kit/ext/colour_page.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/entry_backdrop.h"
#include "ui/menu/kit/ext/entry_text.h"
#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/ext/name_keyboard.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/memory_card/memory_card.h"
#include "ui/menu/screens/new_entry_difficulty/new_entry_difficulty.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace exe = kit::ext::exe;
namespace u1b = kit::ext::u1b;
namespace name_entry = kit::ext::name_entry;

namespace {

// ---- Sites (the jal's address plus 8, read from the executable; "proved" = a walk reaches it, W1 ticks 1240 to 1505) ----------------------------------------------------------------------------------------------------
// 0x285B10, the screen's logic. A tail call keeps the dispatcher's return address (0x24F834 is the dispatcher's call of this screen plus 8).
constexpr Site kTitleText = 0x285B4C, kFadeIn = 0x285B60, kHintSetEntry = 0x24F834;
constexpr Site kKeyboardEnterBack = 0x285C94;
constexpr Site kColourHint = 0x285DA0, kColourNav = 0x285DC4, kColourConfirm = 0x285DE8, kColourCancel = 0x285E1C;
constexpr Site kConfirmHint = 0x285E58, kConfirmNav = 0x285E78, kConfirmDecide = 0x285E8C, kConfirmFade = 0x285E9C;
constexpr Site kSaveHint = 0x285F84, kSaveNav = 0x285FA4, kSaveDecide = 0x285FB8, kSaveFade = 0x285FC8, kSaveEnterStatus = 0x285FFC;
constexpr Site kSavePromptWidth = 0x28605C, kSavePromptColour = 0x286078, kSavePromptText = 0x286090, kYesColour = 0x2860A8, kYesText = 0x2860C0, kNoColour = 0x2860DC, kNoText = 0x2860F4, kCursorColour = 0x28610C,
               kCursorSprite = 0x28612C;
constexpr Site kCardEnterStatus = 0x286174;
constexpr Site kCardLayoutStatus = 0x24F834;   // `0x250848` after the save step: a tail call, so the dispatcher's return address
// 0x285178 (the keyboard) and 0x2843D8 (its header): the kit's (kit/ext/name_keyboard.h). 0x2845F0, the colour page: the shared drawing (kit/ext/colour_page.h).
// 0x284B50, the confirm page.
constexpr Site kCfmHeadWidth = 0x284BD0, kCfmHeadColour = 0x284BEC, kCfmHeadText = 0x284C0C, kCfmTeamLabelColour = 0x284C24, kCfmTeamLabelText = 0x284C3C, kCfmTeamColour = 0x284C5C, kCfmTeamText = 0x284C74,
               kCfmDriverLabelColour = 0x284C8C, kCfmDriverLabelText = 0x284CA4, kCfmDriverColour = 0x284CBC, kCfmDriverText = 0x284CD4, kCfmBarLeft = 0x284D00, kCfmBarRight = 0x284D34, kCfmCardColour = 0x284D68,
               kCfmCardSprite = 0x284D90, kCfmFrameColour = 0x284DC8, kCfmFrameSprite = 0x284DE8, kCfmPanelColour = 0x284E14, kCfmPanelFill = 0x284E2C, kCfmYesColour = 0x284E3C, kCfmYesText = 0x284E54,
               kCfmNoColour = 0x284E68, kCfmNoText = 0x284E80, kCfmCursorColour = 0x284E98, kCfmCursorSprite = 0x284EB8;
// The unlogged packet `0x21F980` appends to the draw chain (the card picture's texture packet): not a call the trace shows.
constexpr Site kCardPacketConfirm = 0x284DB4;

// ---- The game's numbers (immediates of its code) ---------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Texts in the executable.
constexpr std::uint32_t kStartAsText = 0x32E668, kSavePromptTextAddress = 0x32E718, kPlainFormat = 0x3341B0, kYesTextAddress = 0x3341D8, kNoTextAddress = 0x3341E0;
constexpr std::uint32_t kScreenDifficulty = 0x12, kScreenStatusReport = 0x14;
constexpr int kFadeEndTick = 0x78;
constexpr std::uint32_t kStateInit = 0, kStateTeam = 1, kStateDriver = 2, kStateColour = 3, kStateConfirm = 4, kStateSave = 5, kStateCard = 6, kStateLeave = 10;
constexpr std::uint32_t kSubFadeIn = 0, kSubWait = 1, kSubLeaving = 2;

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// The screen's private state: the globals the game keeps for it outside the menu block (the keyboard's cursor at 0x3341E4/E8/EC, the name backups at 0x1D6ACA0 (the team name when the screen was entered, restored on Back)
// and 0x1D6ACB8). The block mirror (64 words) does not reach 0x1E30AD4. Zero is the state the game starts in; the cursor is zeroed whenever a name is finished.
using NamesPool = name_entry::EntryPool;

// The text helpers shared with the factory's colour page and the name pages (kit/ext/entry_text.h).
using kit::ext::entry::centredText;
using kit::ext::entry::copied;
using kit::ext::entry::copyString;
using kit::ext::entry::viewOf;
using name_entry::kDriverLabel;
using name_entry::kTeamLabel;

// 0x284B50: the confirm page: the two names on bars, the chosen card and the YES / NO line.
void drawConfirmPage(MenuKit& kit) {
  const career::Record& record = kit.record();
  const int selected = asInt(kit.word(word::kSelH));
  kit.word(word::kCounter) += 1;
  centredText(kit, 2, 0x44, copied(kit, kStartAsText), kCfmHeadWidth, kCfmHeadColour, kCfmHeadText, 0xFB);
  const std::uint32_t teamLabel = copied(kit, kTeamLabel);
  kit.text(kCfmTeamLabelText, 0, 0x8C, 0x76, teamLabel, kit.colour(kCfmTeamLabelColour, 0xFB));
  kit.text(kCfmTeamText, 0, 0x130, 0x76, u1b::bufferText(kit.context().frame, kPlainFormat, {u1b::FormatArg::text(runtimeText(kit.context().frame, viewOf(record.name_long)))}), kit.colour(kCfmTeamColour, 0xF6));
  const std::uint32_t driverLabel = copied(kit, kDriverLabel);
  kit.text(kCfmDriverLabelText, 0, 0x79, 0x8E, driverLabel, kit.colour(kCfmDriverLabelColour, 0xFB));
  kit.text(kCfmDriverText, 0, 0x130, 0x8E, u1b::bufferText(kit.context().frame, kPlainFormat, {u1b::FormatArg::text(runtimeText(kit.context().frame, viewOf(record.name_short)))}), kit.colour(kCfmDriverColour, 0xF6));
  int y = 0x74;
  for (int bar = 0; bar < 2; ++bar, y += 0x18) {
    fillRect(kit, kCfmBarLeft, 0, y, 300, 0x12, 0x60000000, 0xFFFFFF, 0);
    fillRect(kit, kCfmBarRight, 300, y, 0x154, 0x12, 0x60D0D0D0, 0xFFFFFF, 0);
  }
  kit.sprite(kCfmCardSprite, record.colour_preset + 99, 0, 0xAE, 0xFFFFFF, 1, kit.colour(kCfmCardColour, 0xFB));
  kit.directPacket(kCardPacketConfirm, 0x21F980, {0, 0, 0, 0});
  kit.sprite(kCfmFrameSprite, 0x6F, 0xD0, 0xA7, 0xFFFFFF, 1, kit.colour(kCfmFrameColour, 0xF8));
  fillRect(kit, kCfmPanelFill, 0xD7, 0xAE, 0xD4, 0x84, kit.colour(kCfmPanelColour, 0x85), 0xFFFFFF, 0);
  kit.text(kCfmYesText, 1, 0xFC, 0x14E, exeText(kYesTextAddress), kit.colour(kCfmYesColour, selected == 0 ? 0xF8 : 0xFB));
  kit.text(kCfmNoText, 1, 0x164, 0x14E, exeText(kNoTextAddress), kit.colour(kCfmNoColour, selected != 1 ? 0xFB : 0xF8));
  kit.sprite(kCfmCursorSprite, 0x5F, selected * 0x6A + 0xE6, 0x14E, 0xFFFFFF, 1, kit.colour(kCfmCursorColour, 0xFB));
  kit::ext::entry::backdrop(kit);
}

// The decision of the two confirm pages: the leaving fade runs when the page was confirmed (or Back pressed), the page goes on when it ends.
bool pageDecision(MenuKit& kit, Site navSite, Site decideSite, Site fadeSite, bool& leaving) {
  std::uint32_t& subMode = kit.word(word::kSubMode);
  leaving = false;
  if (subMode == kSubLeaving) leaving = true;
  else {
    kit.listNav(navSite, 2, 1, 0, 0);
    if (subMode == kSubLeaving || kit.listConfirm(decideSite, 0) != 0) leaving = true;
  }
  if (!leaving) return false;
  if (!kit.fadeOutStep(fadeSite)) {
    subMode = kSubLeaving;
    return false;
  }
  return true;
}

// State 6 (the save prompt's YES): the card's save step `0x2ADFD8` (screens/memory_card: the check, the create question, the folder, the file choice, the slot save, "SAVE COMPLETE."), and on its 1 or 2 the status
// report is entered with its layout block (`0x250848(*0x1E306E8)`, a tail call: the dispatcher's site). Proved by W13 (K8 U3a). False when the step reached a branch that is not ported.
bool runCardStep(MenuKit& kit) {
  const SaveStepTick tick = runSaveStep(kit);
  if (tick.unported) return false;
  if (tick.result == 1 || tick.result == 2) {
    kit.enterScreen(kCardEnterStatus, static_cast<int>(kScreenStatusReport), -1, 1);
    kit.word(word::kState) = kStateLeave;
    kit.word(word::kPrelude) = kPreludeHelpStrip;
    kit.word(word::kSubMode) = 0;
    kit.layoutBlock(kCardLayoutStatus, kit.state().outside[outside_word::kLayoutPage]);
  }
  return true;
}

// The screen's words the states read and write (the references the game's code holds in registers).
struct Words {
  std::uint32_t& state;
  std::uint32_t& subMode;
  std::uint32_t& counter;
  std::uint32_t& selection;
  std::uint32_t& textId;
};

// State 0: the names as they were are backed up, the defaults fill an empty team name.
void stepInit(MenuKit& kit, NamesPool& pool, career::Record& record, const exe::ExeTables& tables, Words& w) {
  kit.word(word::kTimer20) = 0;
  w.state += 1;
  copyString(pool.teamBackup, record.name_long);
  copyString(pool.driverBackup, record.name_short);
  if (viewOf(record.name_long).empty()) {
    copyString(record.name_long, tables.defaultTeamName);
    copyString(record.name_short, tables.defaultDriverName);
  }
  hintSet(kit, kHintSetEntry, 0x10);
}

// State 1: the team name's keyboard; Back returns to the difficulty screen.
void stepTeamName(MenuKit& kit, NamesPool& pool, career::Record& record, const exe::ExeTables& tables, Words& w) {
  w.counter += 1;
  const name_entry::KeyResult result = name_entry::runKeyboard(kit, pool.cursor, name_entry::NameKind::Team, tables);
  if (result == name_entry::KeyResult::Accepted) {
    w.counter = name_entry::kDriverPageCounter;
    w.state += 1;
    kit.word(word::kTimer20) = 0;
  }
  name_entry::drawHeader(kit, w.state == kStateTeam);   // the header reads the state word as it is now (2 after an accepted name)
  if (result == name_entry::KeyResult::Back) {
    kit.enterScreen(kKeyboardEnterBack, static_cast<int>(kScreenDifficulty), -1, 1);
    w.subMode = 0;
    kit.word(word::kSelV) = static_cast<std::uint32_t>(2 - record.difficulty);
    w.state = kStateInit;
    copyString(record.name_long, pool.teamBackup);
  }
  w.textId = 9;
  if (asInt(w.counter) > kFadeEndTick) kit.infoNextPage();   // `0x285B10`: a text of more than one page turns to the next
}

// State 2: the driver name's keyboard; Back returns to the team name.
void stepDriverName(MenuKit& kit, NamesPool& pool, career::Record& record, const exe::ExeTables& tables, Words& w) {
  w.counter += 1;
  const name_entry::KeyResult result = name_entry::runKeyboard(kit, pool.cursor, name_entry::NameKind::Driver, tables);
  if (result == name_entry::KeyResult::Accepted) {
    w.counter = name_entry::kDriverPageCounter;
    w.state += 1;
    w.selection = 0;
    kit.word(word::kTimer20) = 0;
  } else if (result == name_entry::KeyResult::Back) {
    kit.word(word::kTimer20) = 0;
    w.state -= 1;
    w.counter = 0;
  }
  name_entry::drawHeader(kit, w.state == kStateTeam);
  if (result == name_entry::KeyResult::Back) copyString(record.name_short, pool.driverBackup);
  w.textId = 10;
}

// State 3: the colour page.
void stepColour(MenuKit& kit, career::Record& record, Words& w) {
  hintSet(kit, kColourHint, 1);
  if (asInt(w.counter) > 0x13 && kit.listNav(kColourNav, 4, 1, 0, 0)) w.counter = 0;
  if (w.subMode == kSubWait) {
    if (kit.listConfirm(kColourConfirm, 0) != 0) {
      w.state += 1;
      record.colour_preset = static_cast<std::int8_t>(w.selection);
      w.selection = 0;
    } else if (kit.listCancel(kColourCancel, 0) != 0) {
      w.state -= 1;
      w.selection = 0;
    }
  }
  kit::ext::colour_page::draw(kit);
  w.textId = 0xB;
}

// State 4: the confirm page.
void stepConfirm(MenuKit& kit, const exe::ExeTables& tables, Words& w) {
  hintSet(kit, kConfirmHint, 7);
  bool leaving = false;
  if (pageDecision(kit, kConfirmNav, kConfirmDecide, kConfirmFade, leaving)) {
    if (w.selection == 0) {
      w.state = kStateSave;
      w.subMode = 0;
      kit::ext::colour_page::storePreset(kit, tables);
    } else {
      w.subMode = 0;
      w.state = kStateTeam;
      w.selection = 0;
    }
  }
  drawConfirmPage(kit);
  w.textId = w.selection + 0xC;
}

// State 5: the save prompt (YES goes to the card's save step, NO to the status report).
void stepSavePrompt(MenuKit& kit, Words& w) {
  hintSet(kit, kSaveHint, 7);
  bool leaving = false;
  if (pageDecision(kit, kSaveNav, kSaveDecide, kSaveFade, leaving)) {
    if (w.selection == 0) {
      w.subMode = 0;
      w.state = kStateCard;
    } else {
      kit.enterScreen(kSaveEnterStatus, static_cast<int>(kScreenStatusReport), -1, 1);
      w.state = kStateLeave;
      kit.word(word::kPrelude) = kPreludeHelpStrip;
      w.subMode = 0;
    }
  }
  w.textId = w.selection + 0xE;
  centredText(kit, 8, 0xCA, copied(kit, kSavePromptTextAddress), kSavePromptWidth, kSavePromptColour, kSavePromptText, 0xFB);
  kit.text(kYesText, 1, 0xFC, 0x14E, exeText(kYesTextAddress), kit.colour(kYesColour, w.selection == 0 ? 0xF8 : 0xFB));
  kit.text(kNoText, 1, 0x164, 0x14E, exeText(kNoTextAddress), kit.colour(kNoColour, w.selection != 1 ? 0xFB : 0xF8));
  kit.sprite(kCursorSprite, 0x5F, asInt(w.selection) * 0x6A + 0xE6, 0x14E, 0xFFFFFF, 1, kit.colour(kCursorColour, 0xFB));
  kit::ext::entry::backdrop(kit);
}

}  // namespace

MenuResult stepNewEntryNames(MenuKit& kit, std::size_t row) {
  if (kit.context().tables.exe == nullptr) return unportedScreen(3, 19, 0);   // the screen's data (executable tables) is part of its input
  NamesPool pool = readPool<NamesPool>(kit.state(), row);
  career::Record& record = kit.record();
  const exe::ExeTables& tables = *kit.context().tables.exe;
  Words w{kit.word(word::kState), kit.word(word::kSubMode), kit.word(word::kCounter), kit.word(word::kSelH), kit.word(word::kTextId)};

  if (w.state != kStateCard) drawNewEntryTitle(kit, kTitleText);
  if (w.subMode == kSubFadeIn && kit.fadeInStep(kFadeIn) == 1) w.subMode = kSubWait;
  switch (w.state) {
    case kStateInit: stepInit(kit, pool, record, tables, w); break;
    case kStateTeam: stepTeamName(kit, pool, record, tables, w); break;
    case kStateDriver: stepDriverName(kit, pool, record, tables, w); break;
    case kStateColour: stepColour(kit, record, w); break;
    case kStateConfirm: stepConfirm(kit, tables, w); break;
    case kStateSave: stepSavePrompt(kit, w); break;
    case kStateCard: {
      if (!runCardStep(kit)) {
        writePool(kit.state(), row, pool);
        return unportedScreen(3, 25, kit.word(word::kState));   // the save step reached a branch that is not ported (docs/behaviour/menus/memory_card.md)
      }
      break;
    }
    default: break;
  }
  writePool(kit.state(), row, pool);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
