// `RaceLoadHooks` (memory audit 2026-12-10, changes A and C): `waitBegins` runs once at the first poll of each wait (a menus' load and a retire's), never without a load, and its failure is the wait's,
// returned by `finish` after the load's own; `raceBegins` runs when `finish` has put a loaded race in place, never after a failed load; everything else is the wrapped loads'.
#include <stdexcept>
#include <string>
#include <vector>

#include "check.h"
#include "core/status.h"
#include "host/race_load_hooks.h"
#include "host/race_start.h"

int g_failures = 0;

namespace {

using namespace kamata;

struct FakeLoads final : host::PlayerRaces {
  std::vector<std::string> calls;
  host::RaceStage& stage() override { throw std::logic_error("no race in place"); }
  void ended(flow::ScreenExit) override { calls.push_back("ended"); }
  bool reloadFails = false, finishFails = false;
  void load(const host::RaceStart&) override { calls.push_back("load"); }
  core::Status reload() override {
    calls.push_back("reload");
    return reloadFails ? core::failed("no retire here") : core::done();
  }
  bool poll() override {
    calls.push_back("poll");
    return true;
  }
  core::Status finish() override {
    calls.push_back("finish");
    return finishFails ? core::failed("the load failed") : core::done();
  }
};

// Moments that write their calls into `loads`.
host::RaceLoadMoments recording(FakeLoads& loads, int& waits, int& races) {
  return {.waitBegins =
              [&]() {
                ++waits;
                loads.calls.push_back("wait");
                return core::done();
              },
          .raceBegins =
              [&]() {
                ++races;
                loads.calls.push_back("race");
              }};
}

}  // namespace

int main() {
  const host::RaceStart start{};
  {   // once a wait, at its first poll, before the wrapped poll; the race's moment after the wrapped finish
    FakeLoads loads;
    int waits = 0, races = 0;
    host::RaceLoadHooks hooked(loads, recording(loads, waits, races));
    CHECK(hooked.poll());   // no load: no hook
    CHECK(waits == 0);
    hooked.load(start);
    hooked.poll();
    hooked.poll();
    CHECK(hooked.finish().ok());
    CHECK(waits == 1 && races == 1);
    CHECK((loads.calls == std::vector<std::string>{"poll", "load", "wait", "poll", "poll", "finish", "race"}));
    CHECK(hooked.reload().ok());   // a retire's wait has its own
    hooked.poll();
    CHECK(waits == 2);
    hooked.finish();
    CHECK(races == 2);
    hooked.poll();   // after the wait: none
    CHECK(waits == 2);
    hooked.ended(flow::ScreenExit::Left);   // passed on
    CHECK(loads.calls.back() == "ended");
  }
  {   // a refused reload begins no wait
    FakeLoads loads;
    loads.reloadFails = true;
    int waits = 0, races = 0;
    host::RaceLoadHooks hooked(loads, recording(loads, waits, races));
    CHECK(!hooked.reload().ok());
    hooked.poll();
    CHECK(waits == 0);
  }
  {   // the wait's failure is returned by finish (the race is in place: its moment runs); the load's own comes first and begins no race; a failure is reported once
    FakeLoads loads;
    int races = 0;
    host::RaceLoadHooks hooked(loads, {.waitBegins = []() { return core::failed("the device was lost"); }, .raceBegins = [&]() { ++races; }});
    hooked.load(start);
    hooked.poll();
    const core::Status first = hooked.finish();
    CHECK(!first.ok() && first.error == "the race's wait: the device was lost");
    CHECK(races == 1);
    CHECK(hooked.finish().ok());
    loads.finishFails = true;
    hooked.load(start);
    hooked.poll();
    const core::Status both = hooked.finish();
    CHECK(!both.ok() && both.error == "the load failed");
    CHECK(races == 2);   // (the second finish above, which succeeded; none for the failed load)
  }
  if (g_failures == 0) std::printf("host_race_load_hooks_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
