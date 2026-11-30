#pragma once
// The turntable (K8, the status report's since K5 item 3; shared with the garage's demo since K8 U5): the driver `0x27F8F8`, its two loads `0x27E7F8` (the car's model) and `0x27E980` (the paint, or the
// engine's model) and the 2D panels it draws over the scene, `0x27EB28` (a car turning in) and `0x27F1A8` (the engine, the leaving half). The status report runs it in its states 1, 2 and 6, the garage in its
// demo states 0x14 to 0x1A: the game's functions test the screen's state word for the garage's states (0x14, 0x15, 0x19, 0x1A), so both callers share one copy (docs/behaviour/menus/status_report.md,
// garage.md). The car itself is a scene request (`view::MenuSceneKind::Turntable`); its set (`TurntableSet`) is named from the loads on.
#include <array>
#include <cstddef>
#include <cstdint>

#include "career/record.h"
#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/kit/menu_state.h"

namespace kamata::ui::menu::kit::ext::turntable {

// The two loads' step words: the game's `0x334138` (the model's) and gp - 0x6534 (`0x33413C`, the paint's), in that order. The caller keeps them in its pool.
struct Steps {
  std::uint32_t model = 0;
  std::uint32_t paint = 0;
};
inline constexpr std::array<std::uint32_t, 2> kStepAddresses = {0x334138, 0x33413C};

// The car model's library load `0x274240` inside `0x27E7F8` step 1 (the status report's branch): the host's answer waits there for the turntable's set (playtest 4).
inline constexpr Site kCarModelSite = 0x27E8C8;
// K8 U5: the garage's demo loads no library car: its state 0x14 loads the resource entry 0x2EB at `kGarageModelSite` (`0x27E7F8` step 1), its state 0x19 the engine's entries ending at `kPaintLastSite`
// (`0x27E980` step 3, the status report's paint load too). The host's answers wait there for the turntable's set as well, so that the demo's car or engine is drawn from its first frame.
inline constexpr Site kGarageModelSite = 0x27E880, kPaintLastSite = 0x27EABC;

// A car table halfword (`car_table::kModelColumn`, `kEngineColumn`, `kTeamColumn`) of the record's `selected_car`.
std::uint16_t selectedCarHalf(const MenuKit& kit, std::size_t column);

// Playtest 4: whose path the turntable's count (the screen's input `outside_word::kTurntableFrames`, the game's gp - 0x5824) comes from on this tick: the engine's while the driver shows the leaving half (its flag
// word 2: `0x22A078` sets the count at that half's first frame), else the car's (`0x229700` at the model's load); `index` the selected car's model or engine (the car table's halfword 0 or 1). The host looks the
// count up in the disc's paths. The status report's and the garage's demo's driver alike.
struct TurntableCount {
  bool engine = false;
  std::uint32_t index = 0;
};
TurntableCount turntableCount(const MenuState& state, const career::Record& record, const exe::ExeTables& exe);

// 0x27F8F8: one tick of the driver. The counter (`0x1E3081C`) at -2 loads the car's model, at -1 the paint (the engine's model in the garage's state 0x19); the flag word (`0x1E30808`) 1 is the car turning in
// until the frame count or a Start press, 2 the leaving half (the engine), which fades out and moves the state word on.
void drive(MenuKit& kit, Steps& steps);

// `0x27EB28` and `0x27F1A8`: the panels (their prompts are not drawn in the garage's states 0x15 and 0x1A).
void drawIntroPanel(MenuKit& kit);
void drawLeavingPanel(MenuKit& kit);

}  // namespace kamata::ui::menu::kit::ext::turntable
