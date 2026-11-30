// The main menu's silhouette clock (ui/menu/screens/main_menu/silhouette_clock.h) and the words the screen writes on its `Silhouette` request, over made-up frame counts. What is protected: the first motion is the
// menu's frame counter modulo 5 (a negative remainder 0); a tick poses the frame as it stands and then steps it; the fade is the stepped frame's ramp (up 48, held, down 48, 0 on the wrap); at a motion's end
// the next motion starts from frame 0 (motion 4 is followed by 0); the tick counter never resets within a visit; a count of 0 (no reader) wraps every tick at fade 0; and the screen's set-up (on the fade-in's
// first step) starts the clock again, from the frame counter the dispatcher has stepped.
#include <cstdio>

#include "check.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/machine/menu_machine.h"
#include "ui/menu/screens/main_menu/main_menu.h"
#include "ui/menu/screens/main_menu/silhouette_clock.h"
#include "view/menu_scene_kinds.h"

int g_failures = 0;

namespace {

using namespace kamata;
using namespace kamata::ui::menu;

void testStart() {
  CHECK(startSilhouette(0).motion == 0 && startSilhouette(7).motion == 2 && startSilhouette(1029).motion == 4);
  CHECK(startSilhouette(0xFFFFFFFDu).motion == 0);   // -3 % 5 is -3: kept as 0 (`0x2360A0`)
  const SilhouetteClock c = startSilhouette(13);
  CHECK(c.frame == 0 && c.ticks == 0);
}

void testRampAndSwitch() {
  const std::array<std::uint32_t, kSilhouetteMotions> frames = {401, 321, 321, 321, 301};
  SilhouetteClock clock = startSilhouette(4);   // motion 4: 301 frames
  std::int32_t lastFade = -1;
  for (std::uint32_t t = 0; t < 301; ++t) {
    const SilhouetteTick tick = stepSilhouette(clock, frames);
    CHECK(tick.motion == 4 && tick.frame == t && tick.ticks == t);
    if (t == 0) CHECK(tick.fade == 1);           // the set-up's tick draws frame 0 at the stepped counter's fade
    if (t == 46) CHECK(tick.fade == 47);
    if (t == 47 || t == 150 || t == 251) CHECK(tick.fade == 48);
    if (t == 252) CHECK(tick.fade == 47);        // the stepped counter 253: 301 - 253 - 1
    if (t == 298) CHECK(tick.fade == 1);
    if (t == 299) CHECK(tick.fade == 0);         // the last frame's step: 301 - 300 - 1
    if (t == 300) CHECK(tick.fade == 0);         // the tick that wraps: the counter is 0
    lastFade = tick.fade;
  }
  CHECK(lastFade == 0);
  CHECK(clock.motion == 0 && clock.frame == 0 && clock.ticks == 301);   // 4 is followed by 0, from frame 0
  const SilhouetteTick next = stepSilhouette(clock, frames);
  CHECK(next.motion == 0 && next.frame == 0 && next.ticks == 301 && next.fade == 1);
}

void testNoCounts() {
  SilhouetteClock clock = startSilhouette(2);
  const std::array<std::uint32_t, kSilhouetteMotions> none{};
  for (std::uint32_t t = 0; t < 6; ++t) {
    const SilhouetteTick tick = stepSilhouette(clock, none);
    CHECK(tick.frame == 0 && tick.fade == 0 && tick.motion == (2 + t) % 5);
  }
}

class Quiet : public MenuServices {
 public:
  std::int32_t sound(Site, SoundFn, std::span<const std::int32_t>) override { return 0; }
  std::uint32_t random(Site) override { return 0; }
};

// The screen itself: its request's words over two visits' worth of ticks.
void testScreenWords() {
  Quiet services;
  KitTables tables;
  tables.silhouetteFrames = {5, 4, 4, 4, 3};
  CallRecorder recorder;
  career::Record record{};
  view::MenuCallFrame frame;
  MenuState state = makeMenuStart();
  MenuPads pads;
  MenuContext context{frame, services, tables, recorder, record};
  MenuKit kit(state, pads, context);
  constexpr std::size_t kRow = 3;   // any pool row: the screen is given its own
  state.block[word::kFrame] = 1031;   // the dispatcher's counter at the set-up tick: motion 1
  const auto words = [&]() -> std::array<std::uint32_t, 4> {
    for (const view::MenuSceneRequest& r : frame.scenes) {
      if (r.kind == view::kindOf(view::MenuSceneKind::Silhouette)) return {r.words[0], r.words[1], r.words[2], r.words[3]};
    }
    return {~0u, ~0u, ~0u, ~0u};
  };
  const std::array<std::array<std::uint32_t, 4>, 7> expected = {{
      {1, 0, 0, 1}, {1, 1, 1, 2}, {1, 2, 2, 3}, {1, 3, 3, 0},   // motion 1's four frames: a short motion's ramp only climbs (the rising test comes first), 0 on the wrap
      {2, 0, 4, 1}, {2, 1, 5, 2}, {2, 2, 6, 3},                 // motion 2 from frame 0, the ticks running on
  }};
  for (std::size_t t = 0; t < expected.size(); ++t) {
    frame.clear();
    recorder.reset();
    stepMainMenu(kit, kRow);
    CHECK(words() == expected[t]);
    state.block[word::kFrame] += 1;
  }
  // A second visit: the fade-in's first step sets the clock up again from the counter (1040 % 5 = 0).
  state.block[word::kSubMode] = 0;
  state.kit.fadeIn = 0x80;
  state.block[word::kFrame] = 1040;
  frame.clear();
  recorder.reset();
  stepMainMenu(kit, kRow);
  CHECK((words() == std::array<std::uint32_t, 4>{0, 0, 0, 1}));
}

}  // namespace

int main() {
  testStart();
  testRampAndSwitch();
  testNoCounts();
  testScreenWords();
  if (g_failures != 0) std::printf("%d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
