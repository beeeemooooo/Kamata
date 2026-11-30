// The title screen's logic (docs/behaviour/title-screen.md): the state machine of `0x24EBB8`, its sound bank wait, the time-out and its leaving fade, Start, the toggle between the demo and the attract script, and
// the picture's arithmetic. The numbers marked [measured] are the oracle's tick trace of the attract loop (word census of the title record `0x1E30800..`, records 3516 to 4456, 2026-11-11); those marked [code] are
// read from the game's code and not seen in a trace. The Start path is [measured] on the owner's recording r2b (capture C5, 2026-11-11). The generated `0x24EBB8` is the reference in tests/v0/v0_title.cpp.
#include <cstdio>
#include <vector>

#include "check.h"
#include "ui/title/title_look.h"
#include "ui/title/title_screen.h"
#include "view/title_frame.h"

int g_failures = 0;

namespace {

using namespace kamata;

// The numbers of the game's code that are data words; the table's words are the chip's (uv, xy) of a made-up sprite, not the game's.
ui::TitleConstants constants() {
  ui::TitleConstants c;
  c.spriteDelay = {180, 210, 240, 300};
  for (int i = 0; i < view::kTitleSprites; ++i) {
    c.spriteTable[static_cast<std::size_t>(3 * i)] = 0x2000000000000000ull + static_cast<std::uint64_t>(i);
    c.spriteTable[static_cast<std::size_t>(3 * i + 1)] = (static_cast<std::uint64_t>(2011 * 16) << 48) | (static_cast<std::uint64_t>(1834 * 16) << 32) | (16u << 16) | 0u;
    c.spriteTable[static_cast<std::size_t>(3 * i + 2)] = (static_cast<std::uint64_t>(2036 * 16) << 48) | (static_cast<std::uint64_t>(2282 * 16) << 32) | (49u * 16u << 16) | (448u * 16u);
  }
  return c;
}

// Steps until a frame says done or `limit` ticks passed; the index of the last step, or -1.
int stepUntilDone(ui::TitleScreen& screen, int limit, view::TitleFrame& last, bool start = false) {
  for (int i = 0; i < limit; ++i) {
    last = screen.step(start);
    if (last.done()) return i;
  }
  return -1;
}

// [measured] The build: the 8th call of the title builds its state: the running state's counter 0 is after step 7 (record 3524), and the counter is the step less 7 from then on (record 3724: counter 200).
void buildAndCounter() {
  ui::TitleScreen screen(constants());
  view::TitleFrame f;
  for (int i = 0; i < 7; ++i) {
    f = screen.step(false);
    CHECK(f.phase == view::TitlePhase::Loading && !f.drawn);
    CHECK(screen.machine().state() == ui::TitleState::Build);
  }
  f = screen.step(false);   // the 8th call
  CHECK(screen.machine().state() == ui::TitleState::Run && screen.machine().counter() == 0);
  CHECK(!f.drawn);
  for (int counter = 1; counter <= 210; ++counter) {
    f = screen.step(false);
    CHECK(f.drawn && f.counter == static_cast<std::uint32_t>(counter));
    const bool cue = !f.sounds.empty();
    CHECK(cue == (counter == 200));   // [code] the cue at the 200th tick
    if (counter < 30) CHECK(!f.sceneDrawn && f.clearAlpha == 0x80);
    if (counter == 30) CHECK(f.sceneDrawn && f.clearAlpha == 0x80);
    if (counter >= 210) CHECK(f.clearAlpha == 0);
  }
}

// [measured] The time-out: counter 900 at record 4424 (step 907), the fade from the next tick, 32 calls of it, and the state of the demo's load at record 4456 with the counter at 932.
void timeOutToDemo() {
  ui::TitleScreen screen(constants());
  view::TitleFrame f;
  const int done = stepUntilDone(screen, 2000, f);
  CHECK(done == 939);
  CHECK(f.exit == view::TitleExit::Demo && f.counter == 932);
  CHECK(f.fading && f.fadeAlpha == 0x80);
  CHECK(!f.sounds.empty() && f.sounds[0] == view::TitleSound::Release);
  // The toggle: the next title's time-out goes to the attract script (the game keeps the word across entries).
  const int again = stepUntilDone(screen, 2000, f);
  CHECK(again == 939);
  CHECK(f.exit == view::TitleExit::Attract);
  const int third = stepUntilDone(screen, 2000, f);
  CHECK(third == 939 && f.exit == view::TitleExit::Demo);
}

// The fade's steps are 4 a call from the first tick after the counter passes 899: alpha 4, 8 .. 0x80 over 32 calls.
void fadeSteps() {
  ui::TitleScreen screen(constants());
  view::TitleFrame f;
  int fadeTicks = 0;
  for (int i = 0; i < 2000 && !f.done(); ++i) {
    f = screen.step(false);
    if (f.fading) {
      ++fadeTicks;
      CHECK(f.fadeAlpha == 4 * fadeTicks);
    }
  }
  CHECK(fadeTicks == 32);
}

// [measured] Start in the waiting state, from the owner's recording `r2b` (record 732 is the handler's change to the title; the press is at record 888 with the counter at 148; the menus' handler word 0x50000 and
// the counter 179 at record 919): the cue, then 32 calls of the fade (the first on the tick of the press), then the menus with the release of the bank.
void startToMenus() {
  ui::TitleScreen screen(constants());
  view::TitleFrame f;
  for (int i = 0; i < 8 + 147; ++i) f = screen.step(false);   // 8 calls of the build, 147 running ticks
  f = screen.step(true);
  CHECK(screen.machine().counter() == 148);
  CHECK(!f.done() && f.fading && f.fadeAlpha == 4);
  CHECK(f.sounds.size() == 1 && f.sounds[0] == view::TitleSound::StartCue);
  CHECK(screen.machine().subMode() == ui::TitleSubMode::StartFade);
  int steps = 1;
  while (!f.done() && steps < 100) {
    f = screen.step(false);   // the fade goes on after the pad is released: sub-mode 2 needs no Start
    ++steps;
  }
  CHECK(steps == 32 && f.exit == view::TitleExit::Menus && f.counter == 179);
  CHECK(!f.sounds.empty() && f.sounds[0] == view::TitleSound::Release);
  // The title built anew: the next step is the build's first.
  f = screen.step(false);
  CHECK(f.phase == view::TitlePhase::Loading && screen.machine().state() == ui::TitleState::Build);
}

// [code] Start does nothing while the sound bank loads (the build's state does not read it).
void startWhileLoading() {
  ui::TitleScreen screen(constants());
  for (int i = 0; i < 7; ++i) screen.step(true);
  CHECK(screen.machine().state() == ui::TitleState::Build);
}

// The picture's arithmetic (0x24A030, 0x249A30, 0x2494C8), at spot values worked by hand from the decompilation.
void pictureArithmetic() {
  const ui::TitleConstants c = constants();
  view::TitleFrame f;
  ui::fillTitlePicture(f, c, 30);
  CHECK(f.gridPhase == (30 + 0x21C) % 0x708 && f.gridScroll == 0x3200 - (f.gridPhase * 0x2580) / 900);
  CHECK(f.gridShift == static_cast<std::uint8_t>(~((f.gridPhase * 0xC0) / 0x1E) & 0xFF));
  CHECK(f.clearAlpha == 0x80 && f.sprites.empty());
  view::TitleFrame g;
  ui::fillTitlePicture(g, c, 30 + 90);
  CHECK(g.clearAlpha == 0x80 - (90 * 0x80) / 0xB4);
  view::TitleFrame h;
  ui::fillTitlePicture(h, c, 30 + 181);   // the logo has been in for one tick: alpha 128 / 30 = 4
  CHECK(h.sprites.size() == 1 && h.sprites[0].index == 0 && h.sprites[0].alpha == (1 << 7) / 30);
  ui::fillTitlePicture(h = {}, c, 30 + 215);   // logo full, the namco mark ramping (delta 5)
  CHECK(h.sprites.size() == 2 && h.sprites[0].alpha == 0x80 && h.sprites[1].alpha == (5 << 7) / 30);
  // PRESS START: from t = 300, delta mod 80 about 40, a triangle of period 80, ramp over 30 ticks.
  CHECK(ui::titleSpriteAlpha(c, 3, 300) == -1);
  CHECK(ui::titleSpriteAlpha(c, 3, 301) == (1 << 7) / 30);
  CHECK(ui::titleSpriteAlpha(c, 3, 300 + 40) == 0x80);
  CHECK(ui::titleSpriteAlpha(c, 3, 300 + 79) == (1 << 7) / 30);   // 80 - 79
  CHECK(ui::titleSpriteAlpha(c, 3, 300 + 80) == 0);   // delta mod 80 == 0: the ramp starts again from zero (drawn at alpha 0)
  // The sprite's place: the chip's words about its offset (1728, 1936), the field's lines doubled.
  const view::TitleSprite s = ui::titleSprite(c, 0, 0x80);
  CHECK(s.x0 == 1834.0f - 1728.0f && s.y0 == (2011.0f - 1936.0f) * 2.0f && s.x1 == 2282.0f - 1728.0f && s.u1 == 448.0f && s.v1 == 49.0f && s.v0 == 1.0f);
}

}  // namespace

int main() {
  buildAndCounter();
  timeOutToDemo();
  fadeSteps();
  startToMenus();
  startWhileLoading();
  pictureArithmetic();
  if (g_failures == 0) std::printf("ui_title_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
