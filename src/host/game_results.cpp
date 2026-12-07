#include "host/game_results.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <utility>

#include "host/menu_flow_screen.h"
#include "host/menu_layers.h"
#include "host/record_sound_steps.h"
#include "ui/menu/kit/ext/results_exit.h"
#include "ui/menu/machine/menu_screen.h"

namespace kamata::host {

namespace {

namespace results = ui::menu::kit::ext::results;
constexpr std::uint32_t kStay = results::kResultStay, kRetry = results::kResultRetry, kReplay = results::kResultReplay, kLeave = results::kResultLeave, kNextRound = results::kResultNextRound;   // R0's answers (`0x212DA8`'s switch)
constexpr std::uint32_t kLayerScreen = kLayerKeyResults;

}  // namespace

GameResults::GameResults(Parts parts) : parts_(std::move(parts)) {
  const int row = ui::menu::findScreenByName("results_dispatch");
  assert(row >= 0 && "the registry has the results dispatcher");
  row_ = row < 0 ? 0 : static_cast<std::size_t>(row);
  picture_.layers = &parts_.layers;
  picture_.overlay = false;   // the results replace the race: a screen of its own, on black
}

void GameResults::note(const std::string& line) {
  if (!parts_.quiet) std::fprintf(stderr, "results: %s\n", line.c_str());
}

// The race's words the results read, at the race's end (the analysis replay runs the lap words again): docs/status/k8/h4.md 1's table.
void GameResults::takeFacts() {
  const RaceSession& session = parts_.races.stage().session();
  const RaceSession::ResultsFacts words = session.resultsFacts();
  ui::menu::RaceFacts facts;
  facts.lapCount = words.lapCount;
  facts.lapRecordCount = words.finishLap;   // the player's car's lap word, which the race's end copied into `finishLap`
  facts.direction = words.direction;
  facts.course = words.course;   // the race's own group (K8 R8: the menus' choice before; a race with no choice, a replay's, showed course 0)
  facts.raceTime = words.raceTime;
  facts.modeSub = words.finishLap;
  facts.position = words.carCount;          // U2b's `position` is the word 0x1DBFD14, the race's car count (h4.md 1)
  facts.finishPosition = words.finishRank;
  facts.lapTimes = words.lapTimes;
  facts.opponent = words.classWord;            // 0x1DBFCEC: the duel's opponent (playtest 3: the other modes' results)
  facts.padsHeld = words.padsHeld;             // 0x1DC0150
  facts.playerFigure = words.playerTravelled;  // *(*0x1DBFD18 + 0x1FC): the free run's figure
  facts.altRecordCount = words.playerLap;      // *(0x1DC0A28) + 0x204: the 99 Trial's laps
  facts.distance = words.distance;             // 0x1DC0A0C: the 99 trial's distance run
  facts.modeSub2 = words.secondFinishLap;      // 0x1DC0A00: the second player's laps plus one
  facts.player = words.winner;                 // 0x1DC0B6C: the player the two-player results speak of
  facts.sectorsRun = words.sectorsRun;         // 0x1DC0998: the run's three sector times
  facts.sectorsShown = words.sectorsShown;     // 0x1DC04B4: the three words the sector page shows beside the record's
  facts_ = facts;
  raceMode_ = words.raceMode;
  analysisShown_ = false;
}

flow::ScreenStatus GameResults::finish(flow::ScreenExit exit) {
  exit_ = exit;
  parts_.menus.endRaceSide();   // the results' sound stops with them (`0x212D48`'s driver resets; the menus restart it at their entry)
  return flow::ScreenStatus::Done;
}

flow::ScreenStatus GameResults::step(const flow::ScreenInput& input, flow::ScreenContext& context) {
  const bool entry = !started_ || context.tick != lastTick_ + 1;
  started_ = true;
  lastTick_ = context.tick;
  exit_ = flow::ScreenExit::Next;
  if (entry) {
    if (context.entered != flow::ScreenExit::Replay) takeFacts();
    // The game's 0x20003 and 0x20004 after a finish: the race's analysis replay, then these results (`0x216620`'s end calls `0x250440` and writes 0x20002).
    // (`replayOffered` is the race's finish: a time-up has no replay and goes straight to the results, as 0x212C70 does.)
    if (!analysisShown_ && parts_.hasReplay && parts_.races.stage().session().replayOffered()) {
      analysisShown_ = true;
      picture_.frame = nullptr;
      parts_.races.stage().askReplay(false);
      return finish(flow::ScreenExit::Replay);
    }
    parts_.menus.beginRaceSide();
  }
  const ui::menu::MenuResult result = parts_.menus.stepRaceSide(row_, input.pads, raceMode_, facts_, context);
  ++ticks_;
  picture_.frame = &parts_.menus.frame();
  parts_.layers.observe(parts_.menus.frame(), kLayerScreen);

  switch (result.kind) {
    case ui::menu::MenuResultKind::Stay: return flow::ScreenStatus::Running;
    case ui::menu::MenuResultKind::Exit:
      if (result.code == kStay) return flow::ScreenStatus::Running;
      if (result.code == kRetry) {   // 0x20000: the race again from its set-up, a fresh load as the pause's retire
        parts_.races.useSoundSteps(soundStepsOf(parts_.menus.record()));
        if (const core::Status reloaded = parts_.races.reload(); !reloaded.ok()) {
          parts_.failure.set("the race cannot be retried: " + reloaded.error);
          return finish(flow::ScreenExit::Left);
        }
        return finish(flow::ScreenExit::Restart);
      }
      if (result.code == kReplay) break;
      if (result.code == kLeave || result.code == kNextRound) return finish(flow::ScreenExit::Next);   // 0x212D48, then 0x50001: the menus, where the runner goes on
      if (noted_.insert(result.code).second) note("the results ended with a code the host does not know (" + std::to_string(result.code) + "); the results go on");
      return flow::ScreenStatus::Running;
    case ui::menu::MenuResultKind::Unported:
      if (noted_.insert(1000 + result.payload[1]).second)
        note("the results reached a part that is not ported (state " + std::to_string(result.payload[2]) + ", reason " + std::to_string(result.payload[1]) + "); back to the menus");
      return finish(flow::ScreenExit::Finished);   // the menus then start again at the main menu (D1425)
    case ui::menu::MenuResultKind::RaceStart: return flow::ScreenStatus::Running;
  }
  // REPLAY (3): the race again from its tape, and back to these results.
  if (parts_.hasReplay && parts_.races.stage().session().replayOffered()) {
    parts_.races.stage().askReplay(true);   // 0x212DA8 case 3 sets 0x1DD2544
    return finish(flow::ScreenExit::Replay);
  }
  if (parts_.hasReplay && parts_.races.stage().devWon()) {   // the developer's win key (D2013): no replay exists for it; the replay screen ends at once (`ReplayFlowScreen`) and the results go on where they were
    if (noted_.insert(2001).second) note("REPLAY was chosen but a race won with the developer's key has none; the results go on");
    return finish(flow::ScreenExit::Replay);
  }
  if (noted_.insert(2000).second) note("REPLAY was chosen but this race has no replay to play; back to the menus");
  return finish(flow::ScreenExit::Finished);
}

}  // namespace kamata::host
