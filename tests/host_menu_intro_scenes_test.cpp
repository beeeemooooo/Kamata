// The opening's scene requests along a run of the menus (K8 R5): the walks' harness does not compare a scene request's words, so this checks them on the real kit frames: the frame counts up by one a tick, a live
// timeline slot is one `IntroSlot` request (one at the first picture, two while it cross-fades into the next), the fade box's alpha is 0 before frame 0x14DC and above it after, the cursor's alpha is within the
// game's range, and the layer the builder makes of the frame holds the opening's quads. Needs the disc: skipped (77) without KAMATA_DISC_FOLDER.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <variant>
#include <vector>

#include "host/control_script.h"
#include "host/menu_data.h"
#include "host/menu_run.h"
#include "host/menu_setup.h"
#include "host/options.h"
#include "render/menu/menu_layer.h"
#include "view/menu_scene_kinds.h"

using namespace kamata;

int g_failures = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                               \
    }                                                             \
  } while (0)

int main() {
  const char* disc = std::getenv("KAMATA_DISC_FOLDER");
  if (disc == nullptr) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER (the extracted disc)\n");
    return 77;
  }
  auto made = host::makeMenuSetup(host::RaceOptions{}, disc, "");
  if (!made.ok()) {
    std::printf("SKIP: the menus' data cannot be read: %s\n", made.error.c_str());
    return 77;
  }
  host::MenuSetup& setup = *made.value;
  host::MenuRun menus({.tables = *setup.data->tables,
                       .layers = setup.data->layers.get(),
                       .colours = setup.data->art.colours.words,
                       .record = setup.record,
                       .quiet = true,
                       .store = setup.store.get(),
                       .textBank = setup.data->textBank.get()});
  // Start at the main menu and at New Entry's first screen: the opening begins at tick 109 of this script (as in the walk shots of docs/status/k8/r5.md).
  const std::vector<host::ScriptedPress> presses = {{host::ScriptedButton::Start, 30}, {host::ScriptedButton::Start, 60}};
  namespace word = view::intro_word;
  std::uint32_t lastFrame = 0;
  bool seen = false;
  std::size_t quadsAt1000 = 0;
  for (std::uint64_t tick = 0; tick <= 5500; ++tick) {
    if (menus.step(host::scriptedControls(presses, tick))) break;
    const host::ScreenPicture picture = menus.screen().picture();
    const host::MenuScenePicture& scene = *std::get<const host::MenuScenePicture*>(picture);
    const view::MenuSceneRequest* layers = nullptr;
    std::size_t slots = 0;
    for (const view::MenuSceneRequest& r : scene.frame->scenes) {
      if (r.kind == view::kindOf(view::MenuSceneKind::IntroLayers)) layers = &r;
      if (r.kind == view::kindOf(view::MenuSceneKind::IntroSlot)) ++slots;
    }
    if (layers == nullptr) {
      CHECK(slots == 0);
      continue;
    }
    const std::uint32_t frame = layers->words[word::kFrame];
    if (seen) CHECK(frame == lastFrame + 1);
    seen = true;
    lastFrame = frame;
    CHECK(slots <= 3);
    CHECK(layers->words[word::kCursorAlpha] <= 0x80 && layers->words[word::kBoxAlpha] <= 0xFF);
    if (frame < 0x14DD) CHECK(layers->words[word::kBoxAlpha] == 0);
    if (frame > 0x14DD && frame < 0x1554) CHECK(layers->words[word::kBoxAlpha] > 0);
    if (frame >= 0x1518) CHECK(layers->words[word::kCursorAlpha] == 0);
    if (frame >= 0x14DD && frame < 0x1500) CHECK(layers->words[word::kCursorY] >= 99);
    if (frame == 400) CHECK(slots == 0);            // before the first record (frame 0x327)
    if (frame == 1000) CHECK(slots == 1);           // the first picture alone
    if (frame == 1370) CHECK(slots == 2);           // it cross-fades into the second (record at frame 0x528)
    if (frame == 1000) {
      quadsAt1000 = setup.data->layers->build(*scene.frame, 640.0f).layer.quads.size();
    }
  }
  CHECK(seen);
  CHECK(quadsAt1000 > 64);   // the scan lines alone are 64
  if (g_failures != 0) {
    std::printf("host_menu_intro_scenes: %d failures\n", g_failures);
    return 1;
  }
  std::printf("host_menu_intro_scenes: ok\n");
  return 0;
}
