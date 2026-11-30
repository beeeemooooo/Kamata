#pragma once
// A made-up plan of the opening cinematic for the host tests (no disc): the screen's timeline over it is 6 set-up ticks, 10 script ticks and the End step's tick.
#include <vector>

#include "ui/cinematic/cinematic_plan.h"

namespace kamata::tests {

using ui::CinematicOp;
using ui::CinematicShotKind;

// The plan of ui_cinematic_test: a camera shot of 3 rows, a card of 4 ticks and a camera shot of 2 rows with 2 pre-roll ticks and a car. 6 set-up ticks, then 3 + 4 + 4 script ticks and the End step's tick.
inline ui::CinematicPlan makePlan() {
  ui::CinematicPlan plan;
  plan.constants = {0.8f, 0.368f, 1.0f, 65535.0f};
  const auto step = [](CinematicOp op, std::uint16_t arg = 0) { return ui::CinematicStep{op, arg}; };
  plan.steps = {step(CinematicOp::SendChain, 3), step(CinematicOp::SetFlags, 7), step(CinematicOp::SelectScene, 2), step(CinematicOp::Shot, 1), step(CinematicOp::Wait),
                step(CinematicOp::SetFlags, 8), step(CinematicOp::Shot, 6), step(CinematicOp::Wait), step(CinematicOp::SetFlags, 7), step(CinematicOp::Shot, 7), step(CinematicOp::Wait),
                step(CinematicOp::End)};
  const auto rows = [](int n) {
    std::vector<ui::CinematicCameraRow> out(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) out[static_cast<std::size_t>(i)] = {{float(i), 0.0f, 0.0f}, 530.0f, {float(i), 0.0f, 100.0f}, {float(i), 5.0f, 0.0f}};
    return out;
  };
  plan.shots[1] = {CinematicShotKind::Camera, 0, 0, 0, 6, rows(3)};
  plan.shots[6] = {CinematicShotKind::Card, 0, 0, 0, 0, {}};
  plan.shots[7] = {CinematicShotKind::Camera, 0, 2, 1, 0, rows(2)};
  plan.cardTicks = {4, 80, 80, 80, 240};
  for (std::uint32_t v = 0; v < ui::kCinematicViews; ++v) {
    for (const std::uint32_t s : {1u, 7u}) {
      ui::CinematicShotView& view = plan.views[v][s];
      view.present = true;
      view.rectangle = {100.0f, 10.0f, 5000.0f, 160.0f};
      view.roundTrips = 3;
      view.gain = {0.8f, 0.7f, 0.6f};
      view.blend = 0.55f;
      view.curveA = -0.75f;
      view.curveB = 1.5f;
    }
  }
  return plan;
}

}  // namespace kamata::tests
