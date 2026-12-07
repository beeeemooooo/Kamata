// The registry against the ledger (K8 U0d): every ledger row that is a screen has its registry row, with the same key and kind, no registry row is missing from the list, rows are found by their keys, and a screen
// that is not ported says which one it is. The list is generated into `ledger_rows.h` (the ledger is not read at run time).
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

#include "check.h"
#include "menu/ledger_rows.h"
#include "ui/menu/kit/ext/vs_names.h"
#include "ui/menu/machine/menu_machine.h"
#include "ui/menu/screens/runner_grand_prix/runner_grand_prix.h"
#include "ui/menu/screens/select_course/select_course.h"
#include "ui/menu/screens/vs_entry/vs_pool.h"

int g_failures = 0;

namespace {

using namespace kamata::ui::menu;

class Quiet : public MenuServices {
 public:
  std::int32_t sound(Site, SoundFn, std::span<const std::int32_t>) override { return 0; }
  std::uint32_t random(Site) override { return 0; }
};

// A fresh state, context and kit around one step.
struct Rig {
  Quiet services;
  kamata::view::MenuCallFrame frame;
  MenuState state = makeMenuStart();
  CallRecorder calls;
  KitTables tables;
  kamata::career::Record record{};
  MenuPads pads;
  MenuContext context{frame, services, tables, calls, record};
  MenuKit kit{state, pads, context};
};

// The VS states run behind the VS machine, which enters the car pages (VS05, VS09) only from a profile that owns a car (the profile page offers OK when it counts one): on a fresh pool both players' chosen
// car is row 0, so both own it (its state byte above 1). Without it the car page's carousel has no car to stop on, a contract violation (vs_player_car.cpp).
void seedVsPool(MenuState& state) {
  namespace vs = kit::ext::vs;
  vs::Pool& pool = vs::poolOf(state);
  for (std::uint32_t player = 0; player < 2; ++player) vs::setByte(pool, vs::kPlayerBytes + vs::kPlayerStride * player + vs::area::kCars, 2);
}

}  // namespace

int main() {
  const auto registry = screenRegistry();
  CHECK(registry.size() == std::size(kamata::menutest::kLedgerRows));
  CHECK(registry.size() <= kMaxScreens);

  std::set<std::string> names;
  for (const kamata::menutest::LedgerRow& row : kamata::menutest::kLedgerRows) {
    const int found = findScreenByName(row.name);
    CHECK(found >= 0);
    if (found < 0) {
      std::printf("ledger row %s (%s) has no registry row\n", row.id, row.name);
      continue;
    }
    const ScreenEntry& entry = registry[static_cast<std::size_t>(found)];
    CHECK(entry.kind == row.kind && entry.group == row.group && entry.screen == row.screen && entry.sub == row.sub);
    CHECK(entry.step != nullptr);
    CHECK(names.insert(row.name).second);   // names are unique
    if (row.kind == ScreenKind::Dispatcher) CHECK(findScreen(row.group, row.screen) == found);
  }
  CHECK(findScreen(2, 0x0E) == -1 && findScreen(7, 7) == -1);   // ids no table reaches

  // A screen that is not ported (its step is the stub) says so and which screen it is (its key), and draws nothing. A ported screen is whatever step does not say `Unported` on a fresh state: no list of ported
  // screens is kept here (K3). The count of stubs that remain is printed.
  std::size_t stubs = 0;
  std::string stubNames;       // the screens that say they are not ported, for the printed line
  std::size_t firstStub = 0;   // the first screen that says it is not ported (no list of them is kept here: the screens get ported one by one)
  for (std::size_t i = 0; i < registry.size(); ++i) {
    Rig rig;
    if (registry[i].kind == ScreenKind::VsState) seedVsPool(rig.state);
    const MenuResult result = registry[i].step(rig.kit, i);
    if (result.kind != MenuResultKind::Unported) continue;   // ported
    if (stubs == 0) firstStub = i;
    ++stubs;
    stubNames += std::string(stubNames.empty() ? "" : ", ") + std::string(registry[i].name);
    CHECK(result.code == registry[i].group && result.payload[0] == registry[i].screen && result.payload[2] == registry[i].sub);
    CHECK(rig.frame.calls.empty());
  }
  CHECK(stubs > 0 && stubs < registry.size());   // the main menu at least is ported, and the work is not finished

  // The machine reports a stub reached by the words.
  {
    Rig rig;
    rig.state.block[word::kGroup] = registry[firstStub].group;
    rig.state.block[word::kScreen] = registry[firstStub].screen;
    const MenuResult result = stepMenu(rig.state, rig.pads, rig.context);
    CHECK(result.kind == MenuResultKind::Unported && result.code == registry[firstStub].group && result.payload[0] == registry[firstStub].screen);
  }

  // The Grand Prix runner's race start carries the course card's music (`race_start::kTrack`, playtest 3): the card entered and never stepped holds no choice (-1), which the runner hands over, not the designed 0.
  {
    Rig rig;
    const int runnerRow = findScreenByName("runner_grand_prix"), cardRow = findScreenByName("select_course");
    CHECK(runnerRow >= 0 && cardRow >= 0);
    if (runnerRow >= 0 && cardRow >= 0) {
      enterSelectCourse(rig.kit, static_cast<std::size_t>(cardRow), SelectCourseArgs{});
      CHECK(selectCourseTrack(rig.state, static_cast<std::size_t>(cardRow)) == -1);
      rig.state.block[word::kState] = 5;   // the runner's state after the card: its race start
      const MenuResult result = stepRunnerGrandPrix(rig.kit, static_cast<std::size_t>(runnerRow));
      CHECK(result.kind == MenuResultKind::RaceStart && static_cast<std::int32_t>(result.payload[race_start::kTrack]) == -1);
    }
  }

  if (g_failures == 0) {
    std::printf("menu registry: ok (%zu screens, %zu handlers outside it)\n", registry.size(), std::size(kamata::menutest::kLedgerHandlers));
    std::printf("not ported (%zu of %zu, on a fresh state): %s\n", stubs, registry.size(), stubNames.c_str());
  }
  return g_failures == 0 ? 0 : 1;
}
