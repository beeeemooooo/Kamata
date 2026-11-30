// The race-start flyover of every course the game has, in both directions, over the user's own disc (KAMATA_DISC_FOLDER or KAMATA_DISC_CHD; exit 77, skipped, never passed, without one): the camera stage is
// stepped through every counter of each course's camera path (its shots, the shake included, F6) and no tick may refuse or leave a pose that is not a number. The owner's playtest 5 had the second course of
// the EXTRA Grand Prix stop at its shake (a function refused at tick 446); this walks all the paths so that no other shot of the disc can. The camera path's shots are the disc's; the car the
// shots that follow it are posed from is a fixed one, as the refusals and the finiteness do not depend on where it is.
//
//   kamata_flyover_courses_disc_tests
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "assets/course_pack.h"
#include "assets/release.h"
#include "check.h"
#include "core/library_random.h"
#include "disc_env.h"
#include "load/disc_game.h"
#include "load/race_selection.h"
#include "sim/intro_camera_step.h"
#include "sim/shot_shake.h"
#include "sim/sim_fault.h"

int g_failures = 0;

using namespace kamata;

namespace {

constexpr int kExitSkip = 77;
constexpr std::int32_t kSubsPerGroup = 3;

bool finite(const core::Vec4& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

sim::IntroCar aCar() {
  sim::IntroCar car;
  car.position = {0.0f, 0.0f, 0.0f, 1.0f};
  car.matrix = core::identity();
  return car;
}

}  // namespace

int main() {
  const char* disc = tests::discFromEnvironment();
  if (disc == nullptr || *disc == '\0') {
    std::printf("SKIP: set KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return kExitSkip;
  }
  auto opened = load::DiscGame::open(disc);
  if (!opened.ok()) {
    std::printf("ERROR: %s\n", opened.error.c_str());
    return 2;
  }
  load::DiscGame& game = *opened.value;
  std::size_t flyovers = 0, shakingShots = 0, shakingTicks = 0;
  for (std::int32_t group = 0; group < static_cast<std::int32_t>(assets::kCourseGroups); ++group) {
    for (std::int32_t sub = 0; sub < kSubsPerGroup; ++sub) {
      if (!assets::courseIndexOf(game.release(), group, sub).ok()) continue;   // a pair the game has no course for
      for (const bool reverse : {false, true}) {
        load::RaceSelection selection;
        selection.group = group;
        selection.courseSub = sub;
        selection.reverse = reverse;
        selection.carCount = 14;
        selection.computerCars = 13;
        selection.playerCount = 1;
        const std::string name = "group " + std::to_string(group) + " sub " + std::to_string(sub) + (reverse ? " reverse" : " forward");
        auto view = game.viewData(selection);
        auto race = game.raceData(selection);
        if (!view.ok() || !race.ok()) {
          std::printf("ERROR: %s: %s\n", name.c_str(), view.ok() ? race.error.c_str() : view.error.c_str());
          return 2;
        }
        const sim::IntroPath& path = view.value.intro;
        CHECK(!path.shots.empty());
        sim::CameraState camera;
        sim::ShakeState shake;
        core::LibraryRandomStream random{1};
        sim::IntroCameraInput in;
        in.car = aCar();
        std::size_t shakes = 0;
        for (const sim::IntroEntry& entry : path.shots) shakes += entry.shot.effects && entry.shot.effects->shake;
        shakingShots += shakes;
        const std::int32_t last = path.shots.back().endFrame + 2;   // one past the last shot's end: the stage holds the last shot
        std::int32_t refused = -1;
        std::size_t bad = 0;
        for (std::int32_t counter = 0; counter <= last; ++counter) {
          in.poseCounter = counter;
          try {
            sim::stepIntroCameraStage(camera, path, race.value.data->course, view.value.camera, in, random, shake);
          } catch (const sim::SimFault& fault) {
            refused = counter;
            std::printf("%s: refused at counter %d: %s\n", name.c_str(), counter, fault.what());
            break;
          }
          if (!finite(camera.eye) || !finite(camera.angles) || !std::isfinite(camera.focal) || !std::isfinite(camera.nearDistance)) ++bad;
          if (path.shots[sim::introShotAt(path, counter)].shot.effects && path.shots[sim::introShotAt(path, counter)].shot.effects->shake) ++shakingTicks;
        }
        CHECK(refused < 0);
        CHECK(bad == 0);
        ++flyovers;
        std::printf("%s: %zu shots (%zu with the shake), %d ticks, %zu poses not finite\n", name.c_str(), path.shots.size(), shakes, last + 1, bad);
      }
    }
  }
  std::printf("%zu flyovers played, %zu shaking shots, %zu shaking ticks\n", flyovers, shakingShots, shakingTicks);
  CHECK(flyovers >= 30);       // 15 courses in two directions (the 30 camera-path files)
  CHECK(shakingTicks > 0);     // the disc's shaking shots are among them: the test would otherwise not reach F6
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("OK\n");
  return 0;
}
