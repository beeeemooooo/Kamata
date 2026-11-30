// The painter's dissolve between two car shots (playtest 4, O1), on a device with the disc: `live::MenuScenePainter` through `live::MenuShotRig`, over made-up scene requests of the status report's turntable
// (`TurntableSet` of car row 0, model 0, engine 0, a `CarPaint`, and the `Turntable` request at a car frame), car path 0 of the disc (its first overlap is frames 60 to 149: the first shot lies over the second with
// the alpha falling from 0x80 to 1). What it checks, from the pixels the painter leaves in the target:
//   - the set is built and every picture is drawn (no refusal of the first shot's builder history, the recorder's second picture or the over pass);
//   - the picture at the overlap's first frame (60, alpha 0x80: the first shot alone) is nearly the one of frame 59 (the first shot alone, one frame earlier); the picture at frame 90 (half way) differs from it by
//     much more;
//   - the picture at the overlap's last frame (149, alpha 1: the second shot) is nearly the one of frame 150 (the second shot alone).
// A painter that drew the second shot alone in a dissolve would give a jump at frames 60 and 149. Skipped (77) without the disc or an adapter.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "check.h"
#include "host/live/menu_shot_rig.h"
#include "host/menu_setup.h"
#include "host/options.h"
#include "host/prepared_race.h"
#include "host/turntable_jump.h"
#include "render/execute/readback.h"
#include "view/menu_calls.h"
#include "view/menu_scene_kinds.h"

int g_failures = 0;

using namespace kamata;

namespace {

view::MenuSceneRequest request(view::MenuSceneKind kind, std::initializer_list<std::uint32_t> words) {
  view::MenuSceneRequest r;
  r.kind = view::kindOf(kind);
  std::size_t i = 0;
  for (const std::uint32_t w : words) r.words[i++] = w;
  return r;
}

double meanDifference(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
  double sum = 0.0;
  for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) sum += a[i] > b[i] ? a[i] - b[i] : b[i] - a[i];
  return sum / static_cast<double>(a.size());
}

}  // namespace

int main() {
  host::RaceOptions options;
  options.threads = 8;
  options.width = 480;
  options.height = 270;
  if (host::discPath(options).empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  auto made = host::makeMenuSetup(options, host::discPath(options), "");
  CHECK(made.ok());
  if (!made.ok()) return 1;
  auto rig = host::live::MenuShotRig::make(options, *made.value->data, true, true);
  if (!rig.ok()) {
    std::printf("%s: skipped\n", rig.error.c_str());
    return rig.error.find("no graphics device:") != std::string::npos ? 77 : 1;
  }
  const std::string work = (std::filesystem::temp_directory_path() / ("kamata_turntable_dissolve_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".png")).string();

  view::MenuCallFrame frame;
  host::MenuScenePicture picture;
  picture.frame = &frame;
  picture.layers = made.value->data->layers.get();
  const auto pictureAt = [&](std::uint32_t carFrame) {
    frame.clear();
    frame.scenes.push_back(request(view::MenuSceneKind::TurntableSet, {0, 0, 0}));
    frame.scenes.push_back(request(view::MenuSceneKind::CarPaint, {host::kTurntableShotPaint[0], host::kTurntableShotPaint[1], host::kTurntableShotPaint[2], host::kTurntableShotPaint[3]}));
    frame.scenes.push_back(request(view::MenuSceneKind::Turntable, {view::turntable_word::kPhaseCar, carFrame, 0, 0, 0}));
    const auto shot = rig.value->shoot(picture, work);
    CHECK(shot.ok());
    return render::readTexture(*rig.value->device, *rig.value->target);
  };
  pictureAt(0);   // the set is built on the first picture that names it
  const std::vector<std::uint8_t> p58 = pictureAt(58), p59 = pictureAt(59), p60 = pictureAt(60), p90 = pictureAt(90), p149 = pictureAt(149), p150 = pictureAt(150);
  const double step59 = meanDifference(p59, p60), step149 = meanDifference(p149, p150), normal = meanDifference(p58, p59), half = meanDifference(p60, p90);
  std::printf("host_turntable_dissolve: mean differences: frames 58/59 %.3f, 59/60 %.3f, 60/90 %.3f, 149/150 %.3f\n", normal, step59, half, step149);
  CHECK(normal < 0.25 * half);      // frames 58 and 59 (the first shot alone) are a step like the others
  CHECK(half > 0.25);               // half way is a different picture (the shots differ: the cameras and the car's place); 1.78 before the turntable sweep, 0.42 with it (O3: the car is about a quarter as bright)
  CHECK(step59 < 0.25 * half);      // the dissolve's first frame continues the picture before it (the first shot alone)
  CHECK(step149 < 0.25 * half);     // and its last leads to the one after it (the second shot alone)
  return g_failures == 0 ? 0 : 1;
}
