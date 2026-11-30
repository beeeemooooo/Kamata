// The factory's name entries: states 1 (the team name) and 2 (the driver name) of the machine `0x28F580` (docs/behaviour/menus/factory.md), the pages the TEAM NAME item opens. The keyboard `0x285178` and the header
// over it `0x2843D8` are the kit's (kit/ext/name_keyboard.h): the New Entry screen runs the same functions. Sites are the return addresses of the original's calls (jal address plus 8; checked against walk W5c).
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/entry_text.h"
#include "ui/menu/kit/ext/name_keyboard.h"
#include "ui/menu/screens/factory/factory_internal.h"

namespace kamata::ui::menu::factory {

namespace {

namespace name_entry = kit::ext::name_entry;
using kit::ext::entry::copyString;

// ---- Sites ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// State 1 (the team name).
constexpr Site kTeamFadeIn = 0x28F908, kTeamHint = 0x28F938, kTeamLayout = 0x28F954, kTeamFadeOut = 0x28F998;
constexpr BandSites kTeamBands = {0x28FA24, 0x28FA34, 0x28FA58, 0x28FA70};
// State 2 (the driver name).
constexpr Site kDriverHint = 0x28FA98, kDriverFadeOut = 0x28FAB0;
constexpr BandSites kDriverBands = {0x28FB30, 0x28FB40, 0x28FB64, 0x28FB7C};

// ---- The game's numbers ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr int kHintSet = 10;
constexpr std::uint32_t kSubFadeIn = 0, kSubTyping = 1, kSubDriverDone = 2, kSubLeave = 3;   // the sub-mode `0x1E30828`: the fade in, typing, the driver name finished (fading out), the team page left (fading out)
constexpr std::uint32_t kTeamText = 8, kDriverText = 9;                                      // the text id of the two pages

using NamesPool = name_entry::EntryPool;   // the part of the screen's pool (FactoryPool) these pages use

// The first tick of the page: the hint set, the selection and timers cleared, the layout block, and the two names saved for Back.
void startTeamPage(MenuKit& kit, NamesPool& pool) {
  hintSet(kit, kTeamHint, kHintSet);
  kit.word(word::kSelH) = 0;
  kit.word(word::kSelV) = 0;
  kit.word(word::kCounter) = 0;
  kit.word(word::kTimer20) = 0;   // the keyboard's count of characters typed
  kit.layoutBlock(kTeamLayout, kit.state().outside[outside_word::kLayoutFactory]);
  kit.word(word::kTextId) = kTeamText;
  copyString(pool.teamBackup, kit.record().name_long);
  copyString(pool.driverBackup, kit.record().name_short);
}

// State 1. The tick goes on after the leave's fade out has put the machine back on the main page (the original has no return there): the keyboard and the header run once more with the state word at 0.
void stepTeamPage(MenuKit& kit, NamesPool& pool, const kit::ext::exe::ExeTables& tables) {
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& sub = kit.word(word::kSubMode);
  if (sub == kSubFadeIn) {
    const int fade = kit.fadeInStep(kTeamFadeIn);
    if (fade == 1) sub = kSubTyping;
    else if (fade == 2) startTeamPage(kit, pool);
  }
  if (sub == kSubLeave && kit.fadeOutStep(kTeamFadeOut)) {
    state = kStateMain;
    sub = kSubFadeIn;
    copyString(kit.record().name_long, pool.teamBackup);
  }
  kit.word(word::kTextId) = kTeamText;
  kit.word(word::kCounter) += 1;
  const name_entry::KeyResult result = name_entry::runKeyboard(kit, pool.cursor, name_entry::NameKind::Team, tables);
  name_entry::drawHeader(kit, state == kStateTeam);
  if (result == name_entry::KeyResult::Accepted) {
    sub = kSubTyping;
    state += 1;
    kit.word(word::kCounter) = name_entry::kDriverPageCounter;
    kit.word(word::kTimer20) = 0;
  } else if (result == name_entry::KeyResult::Back) {
    sub = kSubLeave;
  }
}

// State 2: the driver name; accepted, the page fades out to the main page; Back, the team page again with the driver name as it was.
void stepDriverPage(MenuKit& kit, NamesPool& pool, const kit::ext::exe::ExeTables& tables) {
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& sub = kit.word(word::kSubMode);
  hintSet(kit, kDriverHint, kHintSet);
  if (sub == kSubDriverDone && kit.fadeOutStep(kDriverFadeOut)) {
    state = kStateMain;
    sub = kSubFadeIn;
  }
  kit.word(word::kTextId) = kDriverText;
  kit.word(word::kCounter) += 1;
  const name_entry::KeyResult result = name_entry::runKeyboard(kit, pool.cursor, name_entry::NameKind::Driver, tables);
  name_entry::drawHeader(kit, state == kStateTeam);
  if (result == name_entry::KeyResult::Accepted) sub = kSubDriverDone;
  if (result == name_entry::KeyResult::Back) {
    copyString(kit.record().name_short, pool.driverBackup);
    state = kStateTeam;
    kit.word(word::kTimer20) = 0;
  }
}

}  // namespace

MenuResult stepNamePage(MenuKit& kit, std::size_t row) {
  const kit::ext::exe::ExeTables* tables = kit.context().tables.exe;
  if (tables == nullptr) return unportedScreen(kFactoryGroup, kFactoryScreen, kit.word(word::kState));   // the keyboard's keys are the executable's: part of the screen's input
  FactoryPool pool = readPool<FactoryPool>(kit.state(), row);
  const bool team = kit.word(word::kState) == kStateTeam;
  if (team) stepTeamPage(kit, pool.names, *tables);
  else stepDriverPage(kit, pool.names, *tables);
  writePool(kit.state(), row, pool);
  drawBands(kit, team ? kTeamBands : kDriverBands);
  return MenuResult{};
}

}  // namespace kamata::ui::menu::factory
