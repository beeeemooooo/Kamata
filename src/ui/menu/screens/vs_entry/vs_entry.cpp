#include "ui/menu/screens/vs_entry/vs_entry.h"

#include "ui/menu/kit/ext/card_menu.h"
#include "ui/menu/kit/ext/course_data.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/prelude.h"
#include "ui/menu/kit/ext/race_handoff.h"
#include "ui/menu/kit/ext/resource_load.h"
#include "ui/menu/kit/ext/runner_flow.h"
#include "core/contract.h"
#include "core/race_mode.h"
#include "ui/menu/kit/ext/vs_names.h"
#include "ui/menu/kit/ext/vs_frame_race.h"
#include "ui/menu/machine/race_start.h"
#include "ui/menu/screens/select_course/select_course.h"
#include "ui/menu/screens/vs_entry/vs_pool.h"

namespace kamata::ui::menu {

namespace vs = kit::ext::vs;

namespace {

// The sites (the trace's `ra`, probe p5, and the disassembly of the dispatcher's inline range `0x24F334` to `0x24F5C8`).
constexpr Site kTextIdRace = 0x2B21D8, kTextIdMainMenu = 0x2B220C, kTextIdTail = 0x2B2230, kHintSetTail = 0x2B2238;
constexpr Site kEntryLoad = 0x24F390, kEnterMainMenu = 0x24F424, kLayoutMainMenu = 0x24F460, kCardSkip = 0x24F4AC;
constexpr Site kMenusLoad = 0x24F558, kMusicQuery = 0x24F570, kMusicStart = 0x24F584, kEnterMainMenuAfter = 0x24F5A8;

// The screen's states, the dispatcher's word `0x1E30804` (cases of `0x24F334`).
constexpr std::uint32_t kStateStart = 0, kStateLoad = 1, kStateMachine = 2, kStateMode = 3, kStateCourseData = 4, kStateCard = 5, kStatePrepare = 6, kStateStreams = 7, kStateRace = 8, kStateAfterRace = 0xE;
constexpr std::uint32_t kEntryResource = 0x377, kEntryResources = 9, kEntryHeap = 2;   // `0x274120(0x377, 9, 2)`
constexpr int kMainMenu = 4, kMenusGroup = 2;

using CarRows = kit::ext::exe::CarRows;

// The executable's car table: the race's words that come from it (the players' classes and variants) cannot be made without it.
const CarRows& carRowsOf(const MenuKit& kit) {
  const kit::ext::exe::ExeTables* tables = kit.context().tables.exe;
  if (tables == nullptr) core::contractViolation("the VS menu's race needs the executable's car table: the menus ran with no executable tables");
  return tables->carRows;
}

// The registry's first VS state row (`vs_state_00`): the states follow it in order (`sub` is the state's index), which `stateRow` checks.
const int kFirstStateRow = findScreenByName("vs_state_00");

// The row of the state `index` of the table `0x32FE28`, or -1.
int stateRow(std::uint32_t index) {
  const auto rows = screenRegistry();
  const int row = kFirstStateRow + static_cast<int>(index);
  if (kFirstStateRow < 0 || index >= vs::kStates || static_cast<std::size_t>(row) >= rows.size()) return -1;
  const ScreenEntry& entry = rows[static_cast<std::size_t>(row)];
  return entry.kind == ScreenKind::VsState && entry.sub == index ? row : -1;
}

// `0x2B1BF0`: the machine moves to the state the last one named, and what the old state kept is cleared.
void nextState(vs::Pool& pool) {
  const std::uint8_t next = vs::byteAt(pool, vs::kNextState);
  vs::setByte(pool, vs::kStripSet, 0);
  vs::setByte(pool, vs::kState, next);
  vs::setByte(pool, vs::kStep, 0);
  for (std::uint32_t at = vs::kArrowTimersFirst; at <= vs::kArrowTimersLast; ++at) vs::setByte(pool, at, 0);
  for (std::uint32_t at = vs::kCountersFirst; at <= vs::kCountersLast; at += 2) vs::setHalf(pool, at, 0);
  vs::setByte(pool, vs::kHold, 0);
  if (next <= 3 || next == 0xD) vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
  else if (next >= 4 && next <= 0xC) vs::setByte(pool, vs::kBackdrop, vs::kBackdropPlayers);
}

// What `0x2B2088` answers to the dispatcher.
enum class Leave : std::uint32_t { None = 0, Race = 2, MainMenu = 3 };

// `0x2B2088`: the machine word of the entry's pool (0 first tick, 1 running, 2 and 3 the leave) and the handler of the current state. A state that does not return `Stay` (a part not ported) is the tick's answer.
MenuResult runMachine(MenuKit& kit, vs::Pool& pool, Leave& leave) {
  leave = Leave::None;
  std::uint32_t& machine = vs::frameWord(pool, vs::frame_word::kMachine);
  if (machine > 1) {
    if (machine == 2 || machine == 3) {
      const bool race = machine == 2;
      kit.word(word::kPrelude) = 0;
      if (race) kit::ext::card::setTextId(kit, kTextIdRace, 0);   // (then `0x2B1058`: the hub's words, `vs_frame_race.h`)
      kit.hintPort(0);
      if (!race) kit::ext::card::setTextId(kit, kTextIdMainMenu, 0);
      machine = 0;
      leave = race ? Leave::Race : Leave::MainMenu;
      return MenuResult{};
    }
  } else {
    if (machine == 0) {
      kit.hintPort(0);
      machine = 1;
      vs::setByte(pool, vs::kStep, 0);
      vs::setByte(pool, vs::kState, 0);
    }
    const int row = stateRow(vs::byteAt(pool, vs::kState));
    if (row < 0) return unportedScreen(kMenusGroup, 0xD, vs::byteAt(pool, vs::kState));
    const MenuResult stepped = screenRegistry()[static_cast<std::size_t>(row)].step(kit, static_cast<std::size_t>(row));
    if (stepped.kind != MenuResultKind::Stay) return stepped;
    if (stepped.code == vs::kNext) nextState(pool);
    if (stepped.code == vs::kRace || stepped.code == vs::kMainMenu) machine = stepped.code;
  }
  if (vs::byteAt(pool, vs::kHold) == 0) {
    kit::ext::card::setTextId(kit, kTextIdTail, vs::byteAt(pool, vs::kBackdrop));
    hintSet(kit, kHintSetTail, vs::byteAt(pool, vs::kStripSet));
  }
  return MenuResult{};
}

// The leave to the main menu (state 2 of the entry, and the end of the state 0xE): the cursor on the entry's item when the career has one.
void enterMainMenu(MenuKit& kit, Site site) {
  kit.enterScreen(site, kMainMenu, kMenusGroup, 1);
  kit.word(word::kSelV) = entryExists(kit.record()) ? 1u : 0u;
}

// The race the rules chose, from the pool: the two players' pages leave valid cars, so a car past the table is a bug of the menus, not of the player.
vs::RaceChoice raceChoiceOrStop(const vs::Pool& pool, const CarRows& cars) {
  const auto choice = vs::raceChoiceOf(pool, cars);
  if (!choice.ok()) core::contractViolation(choice.error.c_str());
  return choice.value;
}

// The race the rules chose, as the runners hand it over (the host builds the two-player race from the menu's own words with `vsRaceChoice`).
MenuResult raceStart(MenuKit& kit, const vs::RaceChoice& choice) {
  runner_start::RaceStartWords words;
  words.course = choice.course;
  words.timeOfDay = choice.timeOfDay;
  words.classWord = choice.opponents;
  words.laps = choice.laps;
  words.reverse = choice.reverse;
  words.mode = core::word(core::RaceMode::TwoPlayers);
  return runner_start::raceStart(kit, words);
}

// State 3 (`0x24F468`): the hub's mode word 6 (the host's) and on into state 4 in the same call. State 4: the course's data, `0x27DA68` a step a call (the library's file loader, then the course's resource), until it
// is done; then state 5 with the course card entered. State 5: the card (the ready sequence: alternating Crosses of the two players) until it ends. State 6 (`0x24F4B8`): the race's preparation (`0x22C298`, `0x217628`:
// library resets, unlogged), the sound reset and the loading timer cleared. State 7: the stream wait, until it answers. State 8: the race loader `0x217678`, which is the host's (the `RaceStart` result).
MenuResult stepToRace(MenuKit& kit, vs::Pool& pool, std::uint32_t& state) {
  const vs::RaceChoice choice = raceChoiceOrStop(pool, carRowsOf(kit));
  const std::size_t courseRow = static_cast<std::size_t>(findScreenByName("select_course"));
  if (state == kStateMode) ++state;
  if (state == kStateCourseData) {
    std::uint32_t& step = vs::frameWord(pool, vs::frame_word::kCourseStep);
    std::uint32_t& pending = vs::frameWord(pool, vs::frame_word::kLibraryPending);
    if (!kit::ext::courseDataStep(kit, {step, pending, nullptr, &vs::wordByAddress(pool, vs::kLoaderHeapMark)}, core::word(core::RaceMode::TwoPlayers), choice.course, choice.reverse)) return MenuResult{};
    state = kStateCard;
    SelectCourseArgs args;
    args.mode = core::word(core::RaceMode::TwoPlayers);
    args.course = choice.course;
    args.timeOfDay = choice.timeOfDay;
    args.classId = choice.opponents;
    args.reverse = choice.reverse;
    args.skipSite = kCardSkip;
    enterSelectCourse(kit, courseRow, args);
    return MenuResult{};
  }
  if (state == kStatePrepare) {
    kit::ext::soundReset(kit);
    kit.word(word::kTimer24) = 0;
    ++state;
    return MenuResult{};
  }
  if (state == kStateStreams) {
    if (kit::ext::streamsQuiet(kit)) ++state;
    return MenuResult{};
  }
  const MenuResult stepped = stepSelectCourse(kit, courseRow);
  if (stepped.kind != MenuResultKind::Stay) return stepped;
  if (selectCourseFinished(kit.state(), courseRow)) ++state;
  return MenuResult{};
}

// State 0xE, after the race: the menus' loader until it is done, the menus' music, then the main menu or the machine again by `0x1E30870`.
void stepAfterRace(MenuKit& kit, std::uint32_t& state) {
  if (kit.loader(kMenusLoad, LoaderFn::MenusLoad, {0}) != 1) return;
  kit.loaderResets();
  kit::ext::runner::restoreMenuMusic(kit, kMusicQuery, kMusicStart);
  if (kit.word(word::kLeaveTo) == 0) enterMainMenu(kit, kEnterMainMenuAfter);
  else state = kStateStart;
}

}  // namespace

MenuResult stepVsEntry(MenuKit& kit, std::size_t row) {
  vs::Pool& pool = kit.state().screen[row];   // the machine's words are the pool of this row (`vs::poolOf` finds it from outside)
  std::uint32_t& state = kit.word(word::kState);
  switch (state) {
    case kStateStart:
      state = kStateLoad;
      vs::wordByAddress(pool, vs::kLoaderHeapMark) = pointer_word::kLoaderHandle;   // the game copies the loader's heap mark, `0x335004` = `0x335000`; the heap is the loader's (the walks compare it as set)
      kit.word(word::kSubMode) = 0;
      return MenuResult{};
    case kStateLoad:
      if (resourceLoad(kit, kEntryLoad, kEntryResource, kEntryResources, kEntryHeap) != 1) return MenuResult{};
      state = kStateMachine;   // (the game also copies nine of the loader's pointer words, `0x1E308C8`, to `0x1E306C0`: host values, not modelled)
      return MenuResult{};
    case kStateMachine: {
      Leave leave;
      const MenuResult ran = runMachine(kit, pool, leave);
      if (ran.kind != MenuResultKind::Stay) return ran;
      if (leave == Leave::Race) {
        state = kStateMode;
        kit.word(word::kPrelude) = 0;
      } else if (leave == Leave::MainMenu) {
        enterMainMenu(kit, kEnterMainMenu);
        kit.word(word::kPrelude) = kPreludeNone;
        kit.layoutBlock(kLayoutMainMenu, kit.state().outside[outside_word::kLayoutPage]);
      }
      return MenuResult{};
    }
    case kStateMode:
    case kStateCourseData:
    case kStateCard:
    case kStatePrepare:
    case kStateStreams:
      return stepToRace(kit, pool, state);
    case kStateRace:
      return raceStart(kit, raceChoiceOrStop(pool, carRowsOf(kit)));   // the game polls the race loader here (`0x217678`): the race's own load is the host's
    case kStateAfterRace:
      stepAfterRace(kit, state);
      return MenuResult{};
    default:
      // 9 to 0xD (and past the table): the jump table `0x32B0F0` holds `0x250424` for them, the function's epilogue, so the tick does nothing (read from the boot executable's bytes).
      return MenuResult{};
  }
}

vs::RaceChoice vsRaceChoice(const MenuState& state, const kit::ext::exe::CarRows& cars) { return raceChoiceOrStop(vs::poolOf(state), cars); }

}  // namespace kamata::ui::menu
