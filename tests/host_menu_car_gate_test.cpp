// K8 G2: the host's answer to the car model load `0x274240(model, -1, -1, index)` (host/menu_services.cpp) with and without a car gate (host/menu_car_gate.h): no gate answers at once; the garage's site waits while the
// gate says Waiting and is answered when it says Ready or Unavailable; another site (the status report's) never waits. The car select's last load waits on the gate's whole plan (playtest 2.3). No GPU, no disc.
#include <array>
#include <cstdint>

#include "check.h"
#include "host/menu_car_gate.h"
#include "host/menu_services.h"
#include "ui/menu/scene_load_gates.h"
#include "ui/menu/screens/factory/factory.h"
#include "ui/menu/screens/garage/garage.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "ui/menu/kit/ext/turntable.h"

int g_failures = 0;

namespace {

using namespace kamata;

class StubGate final : public host::MenuCarGate {
 public:
  State state = State::Waiting;
  std::uint32_t lastSlot = 0, lastModel = 0;
  State plan = State::Waiting;
  State carState(std::uint32_t slot, std::uint32_t model) const override {
    const_cast<StubGate*>(this)->lastSlot = slot;
    const_cast<StubGate*>(this)->lastModel = model;
    return state;
  }
  State planState() const override { return plan; }
};

// Playtest 2.3: the car select's last load (resource 0x2F4, heap 2) and another resource load of the same screen.
std::int32_t resource(host::HostMenuServices& services, ui::menu::Site site) {
  const std::array<std::int32_t, 3> args = {0x2F4, 1, 2};
  return services.loader(site, ui::menu::LoaderFn::ResourceLoad, args);
}
constexpr ui::menu::Site kCarSelectResourceA = 0x269C28;

constexpr auto kModelLoad = ui::menu::LoaderFn::ModelLoad;
constexpr ui::menu::Site kStatusReportSite = ui::menu::kit::ext::turntable::kCarModelSite;

std::int32_t poll(host::HostMenuServices& services, ui::menu::Site site, std::int32_t model, std::int32_t index) {
  const std::array<std::int32_t, 4> args = {model, -1, -1, index};
  return services.loader(site, kModelLoad, args);
}

}  // namespace

int main() {
  host::HostMenuServices services;
  services.quiet(true);
  CHECK(poll(services, ui::menu::garage::kCarModelSite, 2, 1) == 2);   // no gate: made at once

  StubGate gate;
  services.useCarGate(&gate);
  CHECK(poll(services, ui::menu::garage::kCarModelSite, 2, 1) == 1);   // waiting: the index again (not made)
  CHECK(gate.lastSlot == 1 && gate.lastModel == 2);
  gate.state = host::MenuCarGate::State::Ready;
  CHECK(poll(services, ui::menu::garage::kCarModelSite, 2, 1) == 2);
  gate.state = host::MenuCarGate::State::Unavailable;   // a failed build, or a slot past the set's six cars: answered, never held
  CHECK(poll(services, ui::menu::garage::kCarModelSite, 2, 7) == 8);
  gate.state = host::MenuCarGate::State::Waiting;
  // Playtest 4: the status report's turntable car waits for the whole plan's set (its car, engine and paths), not for a slot; answered once the plan is ready or has failed.
  gate.plan = host::MenuCarGate::State::Waiting;
  CHECK(poll(services, kStatusReportSite, 4, 0) == 0);
  gate.plan = host::MenuCarGate::State::Ready;
  CHECK(poll(services, kStatusReportSite, 4, 0) == 1);
  gate.plan = host::MenuCarGate::State::Unavailable;
  CHECK(poll(services, kStatusReportSite, 4, 0) == 1);
  gate.plan = host::MenuCarGate::State::Waiting;
  // pt-select (D1946): the factory's car page's paint polls (the load's and the car sub-page's) wait for the set of its car; answered once it is ready or has failed.
  for (const ui::menu::Site site : {ui::menu::factory::kPaintLoadSite, ui::menu::factory::kCarPaintReloadSite}) {
    const std::array<std::int32_t, 4> paint = {4, 2, 1, 5};   // the model, index % 3, index / 3, the index
    gate.plan = host::MenuCarGate::State::Waiting;
    CHECK(services.loader(site, kModelLoad, paint) == 5);
    gate.plan = host::MenuCarGate::State::Ready;
    CHECK(services.loader(site, kModelLoad, paint) == 6);
    gate.plan = host::MenuCarGate::State::Unavailable;
    CHECK(services.loader(site, kModelLoad, paint) == 6);
  }
  gate.plan = host::MenuCarGate::State::Waiting;

  // The car select's list waits for the whole plan's set (playtest 2.3); its other loads, and the load without a gate, never wait.
  host::HostMenuServices ungated;
  ungated.quiet(true);
  CHECK(resource(ungated, ui::menu::select_car::kListLoadSite) == 1);
  // The card-busy query (0x297FE0) answers 1 for busy: the host has no card traffic, so it is always ready (0), with or without a gate; the status report's state 1 and the VS car page's wait both end on the first poll.
  CHECK(ungated.loader(0x24F988, ui::menu::LoaderFn::CardBusy, {}) == 0);
  CHECK(services.loader(0x24F988, ui::menu::LoaderFn::CardBusy, {}) == 0);
  CHECK(resource(services, ui::menu::select_car::kListLoadSite) == 0);   // waiting
  CHECK(resource(services, kCarSelectResourceA) == 1);
  gate.plan = host::MenuCarGate::State::Ready;
  CHECK(resource(services, ui::menu::select_car::kListLoadSite) == 1);
  gate.plan = host::MenuCarGate::State::Unavailable;   // a failed build: answered, the list shows what it has
  CHECK(resource(services, ui::menu::select_car::kListLoadSite) == 1);

  // K8 U5: the garage's demo loads its car (state 0x14) and its engine (state 0x19) through resource entries: both wait for the turntable's set; answered once it is ready or has failed, at once with no gate.
  for (const ui::menu::Site site : {ui::menu::kit::ext::turntable::kGarageModelSite, ui::menu::kit::ext::turntable::kPaintLastSite}) {
    CHECK(resource(ungated, site) == 1);
    gate.plan = host::MenuCarGate::State::Waiting;
    CHECK(resource(services, site) == 0);
    gate.plan = host::MenuCarGate::State::Ready;
    CHECK(resource(services, site) == 1);
    gate.plan = host::MenuCarGate::State::Unavailable;
    CHECK(resource(services, site) == 1);
  }

  // Every row of the screens' table (ui/menu/scene_load_gates.h): answered at once with no gate; with one, held while the state it names says Waiting (its own answer), answered when Ready or Unavailable.
  for (const ui::menu::SceneLoadGate& row : ui::menu::sceneLoadGates()) {
    const bool model = row.fn == kModelLoad;
    const std::array<std::int32_t, 4> modelArgs = {3, -1, -1, 2};
    const std::array<std::int32_t, 3> resourceArgs = {0x2F4, 1, 2};
    const auto ask = [&](host::HostMenuServices& s) { return model ? s.loader(row.site, row.fn, modelArgs) : s.loader(row.site, row.fn, resourceArgs); };
    const std::int32_t done = model ? 3 : 1, held = row.answer == ui::menu::SceneWaitAnswer::Arg3 ? 2 : 0;
    CHECK(ask(ungated) == done);
    host::MenuCarGate::State& named = row.gate == ui::menu::SceneGate::Plan ? gate.plan : gate.state;
    gate.plan = gate.state = host::MenuCarGate::State::Ready;
    named = host::MenuCarGate::State::Waiting;
    CHECK(ask(services) == held);
    named = host::MenuCarGate::State::Ready;
    CHECK(ask(services) == done);
    named = host::MenuCarGate::State::Unavailable;
    CHECK(ask(services) == done);
    if (row.gate == ui::menu::SceneGate::CarSlot) CHECK(gate.lastSlot == 2 && gate.lastModel == 3);
  }
  return g_failures == 0 ? 0 : 1;
}
