#pragma once
// The menus' loads that wait for the host's 3D scene (K8 G2, playtest 2.3 and 4, K8 U5): each row names a load by its site and its loader function, what it waits for, and what it answers while it waits.
// The screens own these sites; the host's services (host/menu_services.cpp) look a load up here and ask their car gate (host/menu_car_gate.h), so the rule of which load waits lives with the screens, not in
// the host. A host with no gate answers every load at once.
#include <array>
#include <cstdint>
#include <span>

#include "ui/menu/kit/ext/turntable.h"
#include "ui/menu/kit/menu_services.h"
#include "ui/menu/screens/factory/factory.h"
#include "ui/menu/screens/garage/garage.h"
#include "ui/menu/screens/select_car/select_car.h"

namespace kamata::ui::menu {

// What a load waits for: the whole set of the screen's latest plan (its cars, engines, awards or turntable), or the model of the load's first argument in the slot of its fourth (a car list's one car).
enum class SceneGate : std::uint8_t { Plan, CarSlot };
// What a load answers while it waits: 0 (a resource load: not started or busy) or its fourth argument (a car model's load: how many it has made, the index it asks with, so not yet the one more it waits for).
enum class SceneWaitAnswer : std::uint8_t { Zero, Arg3 };

struct SceneLoadGate {
  Site site;
  LoaderFn fn;
  SceneGate gate;
  SceneWaitAnswer answer;
};

inline constexpr std::array<SceneLoadGate, 7> kSceneLoadGates = {{
    // Playtest 2.3: the car select's last load (`0x2694D0` case 6, resource 0x2F4): the list's camera opens on its cars.
    {select_car::kListLoadSite, LoaderFn::ResourceLoad, SceneGate::Plan, SceneWaitAnswer::Zero},
    // K8 U5: the garage's demo loads its car (state 0x14, resource 0x2EB) and its engine (state 0x19, the paint load's last entry; the status report's paint load passes it with its set already made).
    {kit::ext::turntable::kGarageModelSite, LoaderFn::ResourceLoad, SceneGate::Plan, SceneWaitAnswer::Zero},
    {kit::ext::turntable::kPaintLastSite, LoaderFn::ResourceLoad, SceneGate::Plan, SceneWaitAnswer::Zero},
    // Playtest 4: the status report's turntable car (`0x27E7F8` step 1): its car, engine and paths.
    {kit::ext::turntable::kCarModelSite, LoaderFn::ModelLoad, SceneGate::Plan, SceneWaitAnswer::Arg3},
    // K8 U5 (D1946): the factory's car page's paint polls (its load's and the car sub-page's): the page fades in on its car.
    {factory::kPaintLoadSite, LoaderFn::ModelLoad, SceneGate::Plan, SceneWaitAnswer::Arg3},
    {factory::kCarPaintReloadSite, LoaderFn::ModelLoad, SceneGate::Plan, SceneWaitAnswer::Arg3},
    // K8 G2: the garage's car list (`0x27B138` state 6): each car waits for its own slot of the scene's set.
    {garage::kCarModelSite, LoaderFn::ModelLoad, SceneGate::CarSlot, SceneWaitAnswer::Arg3},
}};

constexpr std::span<const SceneLoadGate> sceneLoadGates() { return kSceneLoadGates; }

}  // namespace kamata::ui::menu
