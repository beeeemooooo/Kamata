// The opening cinematic's machine and camera in lockstep with the oracle (docs/behaviour/cinematic.md 3.2, 5): the oracle's trace of the attract loop with the cinematic's words in its ranges (the run is described in
// the document: `RRV_ORACLE_RANGES` of the camera block, the projection block, the step's words `0x334E80..0x334F7F`, the view and the pad). The screen is stepped from the set-up (the game's tick 360, the oracle's record 361)
// with no pad and the stream ready at its first poll, and after each tick its words are compared with the oracle's at the end of the same tick:
//   exact: the flags, the shot, the view, whether the shot ended (`0x334E90`), the pre-roll, the cars, the flash's level and step, the camera's row counter, the lens, the eye, the direction, the up vector, the depth-of-field's
//          rectangle and round trips, the grade's six words, the projection block's scales, near and far, the card counter;
//   to a tolerance (our float operations are plain, the game's are the vector unit's): the world-to-view matrix against the pose (the rotation 1e-5, the translation 2e-3) and the heading (1e-6).
//
//   cinematic_camera_lockstep <ticks.kotk> <disc folder or CHD> [--show K]
//   exit 0 when every compared tick agrees, 1 when one differs, 2 on an error, 77 skipped
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

#include "assets/game_files.h"
#include "host/cinematic_plan.h"
#include "trace_image.h"
#include "ui/cinematic/cinematic_screen.h"

namespace {

using kamata::v4::TraceImage;
namespace ui = kamata::ui;
namespace view = kamata::view;

constexpr int kExitSkip = 77;
constexpr std::uint32_t kFirstRecord = 361;   // the oracle's record of the game's tick 360, the set-up's first

class ReadyStream : public ui::CinematicServices {
 public:
  bool streamReady() override { return true; }
  kamata::core::LibraryRandomStream& random() override { return stream; }
  kamata::core::LibraryRandomStream stream{0};
};

struct Checker {
  const TraceImage& trace;
  std::uint32_t record = 0;
  unsigned show = 5;
  unsigned mismatches = 0;
  unsigned long long compared = 0;
  double worstRotation = 0, worstTranslation = 0, worstHeading = 0;

  std::uint32_t u32(std::uint32_t address) const { return trace.read32(address); }
  float f32(std::uint32_t address) const { return std::bit_cast<float>(trace.read32(address)); }

  void bad(const char* name, double oracle, double ours) {
    ++mismatches;
    if (mismatches <= show) std::printf("DIFFERS record %u (the game's tick %u): %s: oracle %.9g, ours %.9g\n", record, record - 1, name, oracle, ours);
  }
  void exact(const char* name, std::uint32_t oracle, std::uint32_t ours) {
    ++compared;
    if (oracle != ours) bad(name, static_cast<double>(oracle), static_cast<double>(ours));
  }
  void exactFloat(const char* name, std::uint32_t address, float ours) {
    ++compared;
    if (u32(address) != std::bit_cast<std::uint32_t>(ours)) bad(name, static_cast<double>(f32(address)), static_cast<double>(ours));
  }
  void near(const char* name, float oracle, float ours, double tolerance, double& worst) {
    ++compared;
    const double d = std::fabs(static_cast<double>(oracle) - static_cast<double>(ours));
    if (d > worst) worst = d;
    if (!(d <= tolerance)) bad(name, static_cast<double>(oracle), static_cast<double>(ours));
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: cinematic_camera_lockstep <ticks.kotk> <disc folder or CHD> [--show K]\n");
    return 2;
  }
  unsigned show = 5;
  for (int i = 3; i + 1 < argc; ++i) {
    if (std::strcmp(argv[i], "--show") == 0) show = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
  }
  {
    std::ifstream probe(argv[1], std::ios::binary);
    if (!probe) {
      std::printf("SKIP: no trace at %s\n", argv[1]);
      return kExitSkip;
    }
  }
  auto game = kamata::assets::GameFiles::open(argv[2]);
  if (!game.ok()) {
    std::printf("SKIP: %s\n", game.error.c_str());
    return kExitSkip;
  }
  const auto planned = kamata::host::cinematicPlanOf(*game.value);
  if (!planned.ok()) {
    std::printf("ERROR: %s\n", planned.error.c_str());
    return 2;
  }
  const ui::CinematicPlan& plan = planned.value;
  if (const auto checked = ui::checkCinematicPlan(plan); !checked.ok()) {
    std::printf("ERROR: %s\n", checked.error.c_str());
    return 2;
  }
  TraceImage trace;
  std::string error;
  if (!trace.open(argv[1], error)) {
    std::printf("ERROR: %s\n", error.c_str());
    return 2;
  }

  ui::CinematicScreen screen(plan);
  ReadyStream stream;
  Checker c{trace};
  c.show = show;
  std::uint32_t counter = 0;
  bool ended = false;
  unsigned long long ticks = 0, sceneTicks = 0;
  while (!ended && trace.next(counter)) {
    if (counter < kFirstRecord) continue;
    c.record = counter;
    const view::CinematicFrame& f = screen.step({}, stream);
    const ui::CinematicMachine& m = screen.machine();
    ++ticks;
    if (f.phase == view::CinematicPhase::Setup) continue;
    c.exact("flags", c.u32(0x334EC0), f.flags);
    if (f.phase == view::CinematicPhase::Ended) {   // the End step: the flags are reset in its tick
      c.exact("flags after End", c.u32(0x334EC0), 0);
      ended = true;
      break;
    }
    const ui::CinematicShotPlan& shot = plan.shots[f.shot];
    c.exact("shot", c.u32(0x334E94), f.shot);
    c.exact("view", c.u32(0x333BF0), f.view);
    c.exact("shot ended", c.u32(0x334E90) != 0 ? 1u : 0u, m.shotRunning() ? 0u : 1u);
    c.exact("pre-roll", c.u32(0x334EB8), m.preroll());
    c.exact("first car", c.u32(0x334E98) == 0 ? 1u : 0u, (shot.cars & 1u) != 0 ? 1u : 0u);
    c.exact("second car", c.u32(0x334E8C) == 1 ? 1u : 0u, (shot.cars & 2u) != 0 ? 1u : 0u);
    c.exactFloat("flash level", 0x334F54, m.flashLevel());
    c.exactFloat("flash step", 0x334F24, m.flashStep());
    if (shot.kind == ui::CinematicShotKind::Card) c.exact("card counter", c.u32(0x334EC4), m.cardCounter());
    if (!f.scene) continue;
    ++sceneTicks;
    const std::size_t rows = shot.rows.size();
    const ui::CinematicCameraRow& row = shot.rows[(m.rowCounter() + rows - 1) % rows];   // the row this tick consumed
    c.exact("row counter", c.u32(0x1E24D60), m.rowCounter());
    c.exactFloat("lens", 0x334F1C, row.lens);
    for (int i = 0; i < 3; ++i) {
      c.exactFloat("eye", 0x1DF9670 + 4 * i, row.eye[static_cast<std::size_t>(i)]);
      c.exactFloat("direction", 0x1DF98A0 + 4 * i, row.target[static_cast<std::size_t>(i)] - row.eye[static_cast<std::size_t>(i)]);
      c.exactFloat("up", 0x1DF06E0 + 4 * i, row.eye[static_cast<std::size_t>(i)] - row.reference[static_cast<std::size_t>(i)]);
    }
    // The world-to-view matrix: its rows are the pose's columns and its last row the eye taken through them negated.
    const auto& pose = f.camera.pose;
    for (int i = 0; i < 3; ++i) {
      const float column[3] = {i == 0 ? pose.row[0].x : i == 1 ? pose.row[0].y : pose.row[0].z, i == 0 ? pose.row[1].x : i == 1 ? pose.row[1].y : pose.row[1].z,
                               i == 0 ? pose.row[2].x : i == 1 ? pose.row[2].y : pose.row[2].z};
      for (int j = 0; j < 3; ++j) c.near("view rotation", c.f32(0x1E24E80 + 16 * static_cast<std::uint32_t>(i) + 4 * static_cast<std::uint32_t>(j)), column[j], 1e-5, c.worstRotation);
    }
    for (int j = 0; j < 3; ++j) {
      const auto& axis = pose.row[j];
      const float t = -(pose.row[3].x * axis.x + pose.row[3].y * axis.y + pose.row[3].z * axis.z);
      c.near("view translation", c.f32(0x1E24E80 + 48 + 4 * static_cast<std::uint32_t>(j)), t, 2e-3, c.worstTranslation);
    }
    c.near("heading", c.f32(0x1DE6D44), f.heading, 1e-6, c.worstHeading);
    c.exact("round trips", c.u32(0x334F20), f.depthOfField.roundTrips);
    for (int i = 0; i < 4; ++i) c.exactFloat("DoF rectangle", 0x1DE6F30 + 4 * static_cast<std::uint32_t>(i), f.depthOfField.rect[static_cast<std::size_t>(i)]);
    c.exactFloat("grade gain 0", 0x334EE0, f.grade.gain[0]);
    c.exactFloat("grade gain 1", 0x334F14, f.grade.gain[1]);
    c.exactFloat("grade gain 2", 0x334EC8, f.grade.gain[2]);
    c.exactFloat("grade blend", 0x334F68, f.grade.blend);
    c.exactFloat("grade curve a", 0x334F2C, f.grade.curveA);
    c.exactFloat("grade curve b", 0x334F64, f.grade.curveB);
    c.exactFloat("projection lens", 0x1DE0CB0, row.lens);
    c.exactFloat("projection x scale", 0x1DE0CB4, plan.constants.projectionXScale);
    c.exactFloat("projection y scale", 0x1DE0CB8, plan.constants.projectionYScale);
    c.exactFloat("projection near", 0x1DE0CB0 + 28, f.camera.nearDistance);
    c.exactFloat("projection far", 0x1DE0CB0 + 32, f.camera.farDistance);
  }
  std::printf("compared %llu words over %llu ticks (%llu with the scene): %u differ; worst view rotation %.2e, translation %.2e, heading %.2e%s\n", c.compared, ticks, sceneTicks, c.mismatches,
              c.worstRotation, c.worstTranslation, c.worstHeading, ended ? "" : "; THE TRACE ENDED BEFORE THE CINEMATIC DID");
  return c.mismatches == 0 && ended ? 0 : 1;
}
