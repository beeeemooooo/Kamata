#pragma once
// The adapter that fills `view::FrameFacts` (a list of views) from the simulation's records (K3 plan 3.1; docs/behaviour/view.md 8): the one place that includes
// both `sim` and `view`. A small library with no SDL, so the tests link it. It holds what the picture needs from tick to tick that the
// simulation does not keep (the previous angle of each wheel, the previous position of each car, the cut counters), so it is called once per
// simulation tick, in order, and the facts it returns are those of the tick `state` is the end of. What it returns depends on the tick it starts at:
// the first call has no tick before it, so its wheel steps are 0 and it reports no cut.
#include <array>
#include <cstdint>

#include "core/outcome.h"
#include "core/race_mode.h"
#include "render/frontend/frame_views.h"
#include "core/status.h"
#include "host/view_choices.h"
#include "sim/billboard_weight.h"
#include "sim/draw_data.h"
#include "sim/camera_state.h"
#include "sim/draw_select.h"
#include "sim/events.h"
#include "sim/lamp_table.h"
#include "sim/scenery.h"
#include "sim/scenery_types.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"
#include "sim/start_signal.h"
#include "sim/view_run.h"
#include "view/view_facts.h"

namespace kamata::host {

// Which car a pool index is drawn as: the race's choice, not the simulation's (the host and the loader know it).
struct CarAppearance {
  std::uint8_t model = 0;
};

// A player's car as the HUD reads it: the class and variant words of the player's menu block (hub +0xC0 and +0xC4 + 0x70 p), from which the car's HUD kind and the two-player tachometer's red zone come.
struct HudCar {
  std::int32_t carClass = 0;
  std::int32_t variant = 0;
};

// `sim::lampTable`'s colours as the view's table (the race car's lamps and the status report's turntable car).
std::array<view::TableColour, view::kTableTypes> tableColoursOf(const sim::LampTable& table);

// The pictures a split frame of this race will have at this window size, by the layouts `makeTwoViews` gives them (the two-player race's two halves; none for the other modes), for `FrameRecorder::prepareViews`:
// writes them to `out` and returns how many. Kept beside the viewports it reads.
std::size_t splitViewRects(core::RaceMode mode, std::uint32_t width, std::uint32_t height, std::array<render::PictureRect, view::kMaxViews>& out);

// A car that moves farther than this between two ticks has been placed, not driven (ours; a car at the game's top speed moves 20 to 25 course units a tick:
// the largest step of the recorded races is a K3 gate figure, docs/behaviour/view.md 8). Measured on the car's own `bodyPosition`, so a turn in place is not a move. A reset that moves a car less than this is not seen as a cut.
inline constexpr float kTeleportDistance = 800.0f;   // in the course's units (the pose's translation, view.md 1): 50 world units of 16

// The game's own scale that turns the camera's words into the picture's: from its data section (`sim::CameraConstants::projectionYScale`), never from the window. (The eye, near and
// far are in the units of the cars and the course and are not scaled: view.md 1.)
struct CameraScales {
  float projectionYScale = 0;   // the projection's y scale (0.46)
};

// What a race gives its adapter. No member has a default: a race input that is left out (the glow, the scenery, the draw data) must never silently mean "none"; a caller that has none says so (`{}` or null).
// `appearance`: which car a pool index is drawn as. `sceneCut` is the host's counter of races started: a new adapter for a new race gets a larger one, so that the renderer sees the cut.
// `hudKind` is the race's HUD kind (the tachometer and panel set: the first player's car's, `assets::hudKindOfCar`, or the two-player race's). `playerCars` are the two players' cars (the second only matters in the two-player race). `billboard` is the course's own (`sim::DrawData::billboard`; the trees' colour weight reads it, an all-zero tint gives weight 0).
// `glow` is the cars' lamp places by status class. `scenery` is the race's scenery data (`sim::ViewData::scenery`): the adapter keeps its lamps of each type and its beacon, which the lamps that show on a field and
// the beacon's lamp are made from (docs/behaviour/scenery-objects.md 4); empty: no object shows a lamp. `classWord`: hub +0xC, the duel's opponent (the HUD's rival markers); 0 for the others.
// `choices` are the player's own (kamata.ini): what the picture shows beyond the game's, never what the race does (view_choices.h). `draw` is the race's draw data (`sim::ViewData::draw`), which a longer draw
// distance reads the neighbouring sections' lists from; it must outlive the adapter (null: the choice has nothing to read, and the game's blocks are drawn).
struct ViewAdapterSetup {
  std::array<CarAppearance, view::kMaxCars> appearance;
  view::CutGeneration sceneCut;
  CameraScales scales;
  std::int32_t hudKind;
  std::array<HudCar, sim::kPlayerSpecCount> playerCars;
  sim::BillboardTint billboard;
  sim::LampGlowData glow;
  sim::SceneryData scenery;
  std::int32_t classWord;
  ViewChoices choices;
  const sim::DrawData* draw;
};

class ViewAdapter {
 public:
  explicit ViewAdapter(const ViewAdapterSetup& setup);

  // The camera, the cars, their wheels, the course blocks the draw selection chose and the cut counters of the tick `state`, `camera` and `selection` end; a failure (the race's car
  // count does not fit the pool, or a car's reflection mode is not one of the table's, D1104) says so and leaves `out` unspecified (the caller keeps it apart from the facts it holds).
  // The adapter's own memory of the previous tick (the wheels' spin, the cars' positions and cut) is not rolled back on a failure, so a refused tick ends the race: it is never retried. The race's data is not read here: the draw frame (the body's matrix, the wheels' anchors and aim, the shadow, the status record number) is `view.carFrames`, which the view side made once for the tick, and the adapter refuses a frame it has already shown (D81);
  // the mesh is the one `CarAppearance::model` names, D82). The HUD is the record the tick's HUD calls (`events.hud`) fold into (docs/behaviour/view.md 5); the fog is the selection's (draw-select.md 5); the cars' level of detail is not filled yet. `view` is the view run's records after the tick (the camera, the draw selection, the start signal that is the props' lit state).
  // `replayTick`: the tick is the game's Replay (its start `0x216408` or its handler `0x216620`), which has no HUD on the screen (playtest 2 B).
  core::Status update(const sim::SimState& state, const sim::ViewRun& view, const sim::Events& events, view::FrameFacts& out, bool replayTick = false);

 private:
  struct CarMemory {
    core::Vec4 position;
    std::array<float, view::kWheelsPerCar> spin;
    view::CutGeneration cut = 0;
  };

  // What the adapter remembers of a scenery slot from the last tick, to give an object that is new or started over a new generation.
  struct SceneryMemory {
    bool alive = false;
    std::int32_t event = -1, type = 0, posedFrame = -1;   // the frame its bones were last posed from (`SceneryObject::posedFrame`)
    core::Vec4 place;                                      // where bone 0 was at the last tick: a path that jumps (the vehicles' in the tunnel) is a cut
    view::CutGeneration generation = 0;
  };

  core::Status sceneryFacts(const sim::SceneryPool& pool, view::SceneryFacts& out);

  std::array<CarAppearance, view::kMaxCars> appearance_;
  std::array<CarMemory, view::kMaxCars> before_{};
  std::uint64_t shownFrames_ = ~std::uint64_t{0};   // the serial of the draw frames the last update showed: a frame is shown once (`update` refuses a repeat)
  std::array<SceneryMemory, sim::kSceneryPool> sceneryBefore_{};
  view::CutGeneration sceneCut_;
  CameraScales scales_;
  sim::BillboardTint billboard_;
  sim::LampGlowData glow_;   // the cars' lamp places by status class (empty: no car glows)
  sim::SceneryLampTable sceneryLamps_;   // the lamps of each scenery type, which `SceneryObject::shownMask` indexes
  sim::SceneryBeacon beacon_;            // the course's beacon: the facing value and the colour record its lamp needs
  ViewChoices choices_;
  const sim::DrawData* draw_ = nullptr;
  std::int32_t classWord_ = 0;   // hub +0xC (`RaceConfig::classWord`): the HUD's duel markers
  std::array<HudCar, sim::kPlayerSpecCount> playerCars_;   // each player's car: the HUD records carry its words
  view::HudFacts secondHud_;   // the second player's record in the two-player race (K6 M2); it starts as a copy of the first's when the second view comes on
  bool secondHudStarted_ = false;
  view::HudFacts hud_;   // the HUD's record: what the driver's calls set and the next tick keeps
  bool started_ = false;
};

}  // namespace kamata::host
