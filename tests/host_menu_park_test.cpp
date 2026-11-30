// K8 U5: the painter keeps a list's set while the garage demo's turntable set is drawn (`live::MenuScenePainter`, `Parked`; the policy `menuParksSet`, `menuParkedAction`), on a device with the disc, over
// made-up scene requests through `live::MenuShotRig` (sets waited for, as the deterministic pictures do). The sequence: a list (one car, row 0), the garage demo's turntable (row 0, model 0, engine 0, the demo
// word set), the same list again, then another list. What it checks:
//   - the list and the demo each build a set; the list's set is parked when the demo's is put in place;
//   - the return to the list builds nothing and the plan is Ready on its first picture (the parked set is back in place);
//   - another list drops the kept set (and is built).
// Skipped (77) without the disc or an adapter.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "check.h"
#include "host/live/menu_shot_rig.h"
#include "host/menu_setup.h"
#include "host/options.h"
#include "host/prepared_race.h"
#include "host/turntable_jump.h"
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

std::uint32_t bitsOf(float f) {
  std::uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

view::MenuSceneRequest paint() {
  return request(view::MenuSceneKind::CarPaint, {host::kTurntableShotPaint[0], host::kTurntableShotPaint[1], host::kTurntableShotPaint[2], host::kTurntableShotPaint[3]});
}

void listFrame(view::MenuCallFrame& frame, std::uint32_t row) {
  frame.clear();
  frame.scenes.push_back(request(view::MenuSceneKind::CarListSet, {1, 5, row}));
  frame.scenes.push_back(paint());
  frame.scenes.push_back(request(view::MenuSceneKind::CarCamera, {bitsOf(-1.5f), bitsOf(-0.03f), bitsOf(75.0f), bitsOf(-10.0f), bitsOf(-1800.0f), 120}));
  frame.scenes.push_back(request(view::MenuSceneKind::CarListCar, {0, bitsOf(-1600.0f), 0, 0, bitsOf(0.3f), bitsOf(-1.5f), row}));
}

void demoFrame(view::MenuCallFrame& frame) {
  frame.clear();
  frame.scenes.push_back(request(view::MenuSceneKind::TurntableSet, {0, 0, 0, 1}));   // [3]: the garage's demo
  frame.scenes.push_back(paint());
  frame.scenes.push_back(request(view::MenuSceneKind::Turntable, {view::turntable_word::kPhaseCar, 30, 0, 0, 0}));
}

}  // namespace

int main(int argc, char** argv) {
  host::RaceOptions options;
  options.debug = argc > 1 && std::string(argv[1]) == "--debug";   // the D3D12 debug layer (its messages are printed at the end)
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
  const std::string work = (std::filesystem::temp_directory_path() / ("kamata_menu_park_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".png")).string();
  host::live::MenuScenePainter& painter = *rig.value->painter;
  using State = host::MenuCarGate::State;

  view::MenuCallFrame frame;
  host::MenuScenePicture picture;
  picture.frame = &frame;
  picture.layers = made.value->data->layers.get();
  const auto shoot = [&]() {
    const auto shot = rig.value->shoot(picture, work);
    CHECK(shot.ok());
    if (!shot.ok()) std::printf("shot: %s\n", shot.error.c_str());
    std::printf("  builds %u, parked %d, plan %d\n", painter.buildsStarted(), painter.holdsParkedSet() ? 1 : 0, static_cast<int>(painter.planState()));
  };

  // (a set put in place is Ready from the picture after its install: its copies are whole on the GPU then)
  listFrame(frame, 0);
  shoot();
  shoot();
  CHECK(painter.buildsStarted() == 1 && painter.planState() == State::Ready && !painter.holdsParkedSet());
  demoFrame(frame);
  shoot();
  CHECK(painter.buildsStarted() == 2 && painter.holdsParkedSet());   // the demo's set in place, the list's kept
  shoot();
  CHECK(painter.buildsStarted() == 2 && painter.planState() == State::Ready && painter.holdsParkedSet());   // the demo goes on: nothing built, the list's set still kept
  listFrame(frame, 0);
  shoot();
  CHECK(painter.buildsStarted() == 2 && painter.planState() == State::Ready);   // back in the view: no build, the list's set ready on the return's first picture
  listFrame(frame, 1);
  shoot();
  CHECK(painter.buildsStarted() == 3 && !painter.holdsParkedSet());   // another list: the kept set (the demo's, after the return) is dropped
  std::printf("host_menu_park: builds %u, parked %d, plan %d\n", painter.buildsStarted(), painter.holdsParkedSet() ? 1 : 0, static_cast<int>(painter.planState()));
  if (options.debug) {   // the painter goes first (its frees on their own threads are joined as it goes), then one more wait lets the layer report what they caused
    rig.value->painter.reset();
    rig.value->device->flush();
    const auto messages = rig.value->device->takeDebugMessages();
    std::size_t errors = 0;
    for (const auto& m : messages) {
      errors += m.error ? 1 : 0;
      std::printf("debug layer %s %d: %s\n", m.error ? "error" : "warning", m.id, m.text.c_str());
    }
    std::printf("host_menu_park: debug layer %s, %zu messages, %zu errors\n", rig.value->device->debugLayerActive() ? "on" : "NOT ON", messages.size(), errors);
    CHECK(errors == 0);
  }
  std::error_code ignored;
  std::filesystem::remove(work, ignored);
  return g_failures == 0 ? 0 : 1;
}
