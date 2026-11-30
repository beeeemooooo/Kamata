// The history entry and the award a results screen pushes, over a made-up record (K8 U6): the best lap's clamp to the lap times the host lends, the time word by the race's mode (the 99 trial stores the best lap, the other
// modes the result word), the nested best-lap call only for the 99 trial's entry, and the award raised in the record. The walk W31 proves the 99 trial's path against the oracle; this covers the rest.
#include <cstdio>

#include "check.h"
#include "ui/menu/kit/ext/results_history.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/machine/menu_machine.h"

int g_failures = 0;

namespace {

using namespace kamata::ui::menu;
namespace race = kamata::ui::menu::kit::ext::race;

class Fake : public MenuServices {
 public:
  std::int32_t sound(Site, SoundFn, std::span<const std::int32_t>) override { return 0; }
  std::uint32_t random(Site) override { return 0; }
};

struct Rig {
  Fake services;
  KitTables tables;
  CallRecorder recorder;
  kamata::career::Record record{};
  kamata::view::MenuCallFrame frame;
  MenuState state;
  MenuPads pads;
  MenuContext context{frame, services, tables, recorder, record};
  MenuKit kit() { return MenuKit(state, pads, context); }
};

}  // namespace

int main() {
  // The best lap: the smallest of the laps run (laps plus one minus one), 599999 when none; the host's count never reads past the block.
  {
    Rig r;
    r.state.race.lapTimes[0] = 5000;
    r.state.race.lapTimes[1] = 3000;
    r.state.race.lapTimes[2] = 4000;
    r.state.race.lapTimes[3] = 100;   // a fourth lap that was not run
    r.state.race.modeSub = 4;         // three laps run
    CHECK(race::bestLap(r.state.race) == 3000);
    r.state.race.modeSub = 1;
    CHECK(race::bestLap(r.state.race) == 599999);
    for (auto& time : r.state.race.lapTimes) time = 7000;
    r.state.race.modeSub = 1000;   // far more laps than the block holds
    CHECK(race::bestLap(r.state.race) == 7000);
  }

  // The 99 trial's entry (kind 4 in mode 4): two calls (the history's and the nested best lap), the best lap as the time word, the details as given.
  {
    Rig r;
    r.state.outside[outside_word::kRaceMode] = 4;
    r.state.race.modeSub = 3;
    r.state.race.raceTime = 123456;
    r.state.race.course = 2;
    r.state.race.direction = 1;
    r.state.race.lapTimes[0] = 9000;
    r.state.race.lapTimes[1] = 8000;
    MenuKit kit = r.kit();
    race::pushHistory(kit, 0x271F28, race::kHistoryKindTrial99, 0, 3, 2);
    CHECK(r.frame.calls.size() == 2);
    CHECK(r.record.history[0].time == 8000);
    CHECK(r.record.history[0].mode_kind() == 4);
    CHECK(r.record.history[0].result == 3);
    CHECK(r.record.history[0].round_or_best_lap == 2);
    CHECK(r.record.history[0].course_and_direction == 2 + 7);
    CHECK(r.record.race_count == 1);
  }

  // Any other kind: one call, the result word as the time.
  {
    Rig r;
    r.state.outside[outside_word::kRaceMode] = 3;
    r.state.race.raceTime = 55555;
    MenuKit kit = r.kit();
    race::pushHistory(kit, 0x2706E0, 3, 0, 0, 0);
    CHECK(r.frame.calls.size() == 1);
    CHECK(r.record.history[0].time == 55555);
    CHECK(r.record.history[0].mode_kind() == 3);
  }

  // The award: the call, then the record's list.
  {
    Rig r;
    MenuKit kit = r.kit();
    race::raiseAward(kit, 0x271EAC, 0x16, 5, 0, 0);
    CHECK(r.frame.calls.size() == 1);
    CHECK(r.record.event_log_count == 1);
    CHECK(r.record.event_log[1].type == 0x16);
  }

  if (g_failures == 0) std::printf("results history: ok\n");
  return g_failures == 0 ? 0 : 1;
}
