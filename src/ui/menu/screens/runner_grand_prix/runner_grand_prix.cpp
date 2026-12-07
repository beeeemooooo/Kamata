#include "ui/menu/screens/runner_grand_prix/runner_grand_prix.h"

#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/runner_tables.h"
#include "ui/menu/kit/ext/runner_flow.h"
#include "ui/menu/machine/race_start.h"
#include "ui/menu/screens/select_class_round/select_class_round.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "ui/menu/screens/select_course/select_course.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace runner = kit::ext::runner;

namespace {

constexpr Site kLayoutBlockCarDone = 0x2825EC;   // (disassembly)
constexpr Site kSelectCue = 0x282550;   // the cue's return address in the trace (k8-w1-v5)
constexpr Site kLayoutBlockEntry = 0x282594;   // 0x250848 in state 0 (the trace's `ra`)

// The game's tables the state 3 reads (indexed by the class's row of four rounds).
using runner::kCourseByRound;   // course of (class, round), 4 words a class
using runner::kLapsByClass;     // laps of the class
using runner::kTimeByRound;     // time of day of (class, round)

constexpr std::uint32_t kClassAddress = 0x1E2D14A, kRoundAddress = 0x1E2D14E;

// The runner's own words: the loading block's `0x1DBFCE0..` that its states write and the sub-screens and the flow read. Padding free.
struct RunnerState {
  std::uint32_t mode = 0;        // 0x1DBFCE0: 0 for the Grand Prix
  std::uint32_t course = 0;      // 0x1DBFCF8
  std::uint32_t timeOfDay = 0;   // 0x1DBFCFC
  std::uint32_t classId = 0;     // 0x1DBFCEC
  std::uint32_t reverse = 0;     // 0x1DBFCF0
  std::uint32_t resultOfClass2 = 0;   // 0x1DBFCF4: 1 when the class is 2
  std::uint32_t laps = 0;        // 0x1DBFD0C
  std::uint32_t loadingWordD14 = 0;   // 0x1DBFD14: set to 0xE, read by the loader
};

MenuResult raceStart(MenuKit& kit, const RunnerState& s) {
  runner_start::RaceStartWords words;   // the Grand Prix leaves the mode and its variant at 0
  words.course = s.course;
  words.timeOfDay = s.timeOfDay;
  words.classWord = s.classId;
  words.round = runner::prefixHalf(kit, kRoundAddress);
  words.laps = s.laps;
  words.reverse = s.reverse;
  MenuResult result = runner_start::raceStart(kit, words);
  result.payload[race_start::kTrack] = static_cast<std::uint32_t>(selectCourseTrack(kit.state(), static_cast<std::size_t>(findScreenByName("select_course"))));
  return result;
}

// The states the results hand back to (K8 H4, `0x2824B0`; read in Ghidra, not walked: no walk reaches the menus after a race). True when `state` is one of them; `out` is then the tick's answer.
//   -3   R2's NEXT (the next round): `0x24C838(1)`, the menus' loader, until it is done, then -2. The host keeps the menus' art loaded across the race, so the loader is done at once (register D1724).
//   -2   `0x335004` = `0x335000` (a loader pointer: no word of the port), then -1 in the same tick.
//   -1   `0x27DA68(course)` (the next round's course data) until done, then state 3 (the course card). Done at once: the card reads no course data in the port (register D1724).
//   0x11 R2's QUIT GP and the leave: `0x1E30850` = 1 is the ending's turn (the handler word 0x60003: the menus' Exit to the ending); else `0x24C838(0)` (polled each tick until done: at once, or 93 polls after the ending), the music to track 4 unless it is
//        playing, the pool's `resultOfClass2` (0x1DBFCF4) = 0, and by `0x1E30870`: 1 the main menu (sub 0, prelude 0), 0 group 3 screen 0x14 (prelude 2), 2 group 3 screen 0x19 (prelude 2).
constexpr std::uint32_t kStateNextRound = static_cast<std::uint32_t>(-3), kStateNextRoundB = static_cast<std::uint32_t>(-2), kStateNextRoundC = static_cast<std::uint32_t>(-1), kStateLeave = 0x11;
constexpr std::uint32_t kAfterCourseData = 3;
constexpr std::size_t kEndingTurn = blockIndex(0x1E30850), kLeaveTo = blockIndex(0x1E30870);
constexpr Site kMenusLoad = 0x282924, kMusicQuery = 0x282938, kMusicStart = 0x28294C, kEnterMainMenu = 0x2829BC, kEnterScreen14 = 0x2829A0, kEnterScreen19 = 0x2829D8;   // (disassembly)

bool stepAfterResults(MenuKit& kit, RunnerState& s, std::uint32_t& state, MenuResult& out) {
  out = MenuResult{};
  if (state == kStateNextRound) {
    state = kStateNextRoundB;   // the menus' loader: done at once
    return true;
  }
  if (state == kStateNextRoundB || state == kStateNextRoundC) {
    state = kAfterCourseData;   // -2 falls into -1; the course data: done at once
    return true;
  }
  if (state != kStateLeave) return false;
  if (kit.word(kEndingTurn) == 1) {
    kit.word(kEndingTurn) = 0;
    s.resultOfClass2 = 0;
    out.kind = MenuResultKind::Exit;
    out.code = kMenuExitEnding;
    return true;
  }
  // The menus' loader `0x24C838(0)` once a tick until it is done: at once on a leave from a race (the menus' art stayed in memory), 93 ticks after the ending (its entry 900 overwrote the menus' heap) [observed: k8-end-c,
  // ticks 20411 to 20503].
  if (kit.loader(kMenusLoad, LoaderFn::MenusLoad, {0}) != 1) return true;
  kit.loaderResets();
  runner::restoreMenuMusic(kit, kMusicQuery, kMusicStart);
  s.resultOfClass2 = 0;
  const std::uint32_t to = kit.word(kLeaveTo);
  if (to == 1) {
    kit.enterScreen(kEnterMainMenu, 4, 2, 1);
    kit.word(word::kSubMode) = 0;
    kit.word(word::kPrelude) = kPreludeNone;
  } else if (to == 0) {
    kit.enterScreen(kEnterScreen14, 0x14, 3, 1);
    kit.word(word::kPrelude) = kPreludeHelpStrip;
  } else if (to == 2) {
    kit.enterScreen(kEnterScreen19, 0x19, 3, 1);
    kit.word(word::kPrelude) = kPreludeHelpStrip;
  }
  return true;
}

// State 1: the class and round select. The screen is finished once it has chosen: its course, time and direction go into the pool, and the state moves on.
MenuResult stepClassState(MenuKit& kit, std::size_t row, RunnerState& s) {
  std::uint32_t& state = kit.word(word::kState);
  const std::size_t classPool = static_cast<std::size_t>(findScreenByName("select_class_round"));
  const MenuResult stepped = stepSelectClassRound(kit, classPool);
  if (stepped.kind != MenuResultKind::Stay) return stepped;
  const SelectClassRoundResult chosen = selectClassRoundResult(kit.state(), classPool);
  if (chosen.finished) {
    s.course = chosen.course;
    s.timeOfDay = chosen.timeOfDay;
    s.reverse = chosen.reverse;
    state = 2;
  }
  writePool(kit.state(), row, s);
  return MenuResult{};
}

// State 2: the car select (not ported here: the registry's `select_car`).
MenuResult stepCarState(MenuKit& kit) {
  // The car select (not ported: `select_car` is the next writer's).
  const int carRow = findScreenByName("select_car");
  const MenuResult stepped = screenRegistry()[static_cast<std::size_t>(carRow)].step(kit, static_cast<std::size_t>(carRow));
  if (stepped.kind != MenuResultKind::Stay) return stepped;
  // The car select hands over with the flag word 0xB: the runner draws the layout call again (site `0x2825EC`, from the disassembly: not proved) and clears the flag; state 3 runs on the next tick.
  if (kit.word(word::kFlag) == 0xB) {
    kit.layoutBlock(kLayoutBlockCarDone, kit.state().outside[outside_word::kLayoutRunner]);
    kit.word(word::kFlag) = 0;
  }
  return stepped;
}

// State 3: the course select is entered with what the round's tables hold; the state moves on.
void enterCourseState(MenuKit& kit, RunnerState& s, int classRow, int tableRow) {
  const std::uint32_t at = static_cast<std::uint32_t>(tableRow) * 0x10u + static_cast<std::uint32_t>(static_cast<std::int16_t>(runner::prefixHalf(kit, kRoundAddress))) * 4u;
  s.course = runner::tableWord(kit, kCourseByRound + at);
  s.timeOfDay = runner::tableWord(kit, kTimeByRound + at);
  s.classId = static_cast<std::uint32_t>(classRow);
  s.resultOfClass2 = classRow == 2 ? 1u : 0u;
  s.laps = runner::tableWord(kit, kLapsByClass + static_cast<std::uint32_t>(classRow) * 4u);
  s.reverse = classRow == 3 ? 1u : 0u;
  s.loadingWordD14 = 0xE;
  ++kit.word(word::kState);
  SelectCourseArgs args;
  args.mode = s.mode;
  args.course = s.course;
  args.timeOfDay = s.timeOfDay;
  args.classId = s.classId;
  args.reverse = s.reverse;
  enterSelectCourse(kit, static_cast<std::size_t>(findScreenByName("select_course")), args);
}

}  // namespace

MenuResult stepRunnerGrandPrix(MenuKit& kit, std::size_t row) {
  RunnerState s = readPool<RunnerState>(kit.state(), row);
  std::uint32_t& state = kit.word(word::kState);
  const int classRow = static_cast<std::int16_t>(runner::prefixHalf(kit, kClassAddress));
  // The class's row of the tables: the class itself, except when the grand prix is past the fourth milestone and the class is 1 to 3, which share row 6.
  const int tableRow = (kit.record().gp_progress < 5 || classRow < 1 || classRow > 3) ? classRow : 6;

  ++kit.word(blockIndex(0x1E30858));
  // The select cue `0x2A0A50(0x227, 0xFFFF, 3)` the game makes when this counter reaches 60 in state 1 (k8-w1-v5 logs the function: tick 1709, return address 0x282450); the voice request inside it is dropped as
  // the library's own (docs/behaviour/menus/runner_grand_prix.md).
  if (state == 1 && kit.word(blockIndex(0x1E30858)) == 60) kit.sound(kSelectCue, SoundFn::SoundStart, {0x227, 0xFFFF, 3});
  // K8 H4: the states the results hand back to (docs/status/k8/h4.md 1; Ghidra, not walked). The word is unsigned here and the game's is signed: these come before the `state >= 5` answer below.
  if (MenuResult back; stepAfterResults(kit, s, state, back)) {
    writePool(kit.state(), row, s);
    return back;
  }
  if (state == 0) {
    // 0x250848(*0x1E306EC): the layout block of the screen (the argument is the loader's pointer, in no block of the trace).
    kit.layoutBlock(kLayoutBlockEntry, kit.state().outside[outside_word::kLayoutRunner]);
    state = 1;
    runner::setPrefixHalf(kit, 0x1E2D142, 0);
    s.mode = 0;
    enterSelectClassRound(kit, static_cast<std::size_t>(findScreenByName("select_class_round")));
  }
  if (state == 1) return stepClassState(kit, row, s);
  if (state == 2) return stepCarState(kit);
  if (state == 3) enterCourseState(kit, s, classRow, tableRow);
  if (state == 4) {
    const std::size_t courseRow = static_cast<std::size_t>(findScreenByName("select_course"));
    const MenuResult stepped = stepSelectCourse(kit, courseRow);
    if (stepped.kind != MenuResultKind::Stay) return stepped;
    if (selectCourseFinished(kit.state(), courseRow)) ++state;
  }
  writePool(kit.state(), row, s);
  // State 5 on: the game's Now Loading (the loader's polls, the resource loads, the library's seeding and draws, the music start) is the flow's loading screen, not the menus'.
  if (state >= 5) return raceStart(kit, s);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
