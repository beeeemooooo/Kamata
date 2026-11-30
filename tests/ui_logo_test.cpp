// The Namco logo screen's logic (docs/behaviour/logo-screen.md): the lerp, the six timers, the parts' stages, the script's phases and the picture it hands over. Disc-free: the dots are made here.
// What each check protects is named at it; the generated functions are the reference in `v0_ports` (tests/v1/v0_cases/logo_*), the oracle's frames in `ui_logo_disc`.
#include <cmath>
#include <cstdio>
#include <vector>

#include "check.h"
#include "ui/logo/dot_cloud.h"
#include "ui/logo/logo_screen.h"
#include "ui/logo/parts.h"
#include "view/logo_frame.h"

int g_failures = 0;

namespace {

using namespace kamata;

ui::LogoConstants constants() {
  ui::LogoConstants c;
  c.anchorY = 32736.0f;
  c.expansion = 1.4f;
  c.partStartAngle = -0.7853981852531433f;
  c.partSweepAngle = -1.5707963705062866f;
  c.letterX = {197, 238, 289, 338, 382};
  c.letterY = 201;
  return c;
}

// Two dots per group, groups 0 to 5 in order.
std::vector<ui::LogoDot> dots() {
  std::vector<ui::LogoDot> d;
  for (int g = 0; g < 6; ++g) {
    for (int k = 0; k < 2; ++k) {
      ui::LogoDot dot;
      dot.x = 3000 + g * 400 + k * 37;
      dot.y = 1700 + k * 80 + g * 3;
      dot.red = static_cast<std::uint8_t>(10 + g * 20 + k);
      dot.group = static_cast<std::uint8_t>(g);
      d.push_back(dot);
    }
  }
  return d;
}

// 0x2B7D70: p' = (p - a) * s + a for the two scales, on x and y, each operation rounded on its own.
void lerp() {
  const ui::ScaledPair p = ui::scaledAbout({100.0f, 40.0f}, {32.0f, 20.0f}, 1.0f, 0.5f);
  CHECK(p.first.x == 100.0f && p.first.y == 40.0f);
  CHECK(p.second.x == 66.0f && p.second.y == 30.0f);
  const float a = 16777216.0f, s = 1.0000001f;
  const ui::ScaledPair q = ui::scaledAbout({a + 2.0f, 0.0f}, {a, 0.0f}, s, s);
  CHECK(q.first.x == (2.0f * s) + a);
}

// 0x2B7DA8: a group that has not started keeps its timer; a started one counts down, swings out while (60 - timer) / 5 runs to 1, then back by timer / 55; its alpha is min(timer, 2).
void timers() {
  ui::DotCloud cloud(dots(), constants());
  cloud.stepTimers();
  CHECK(cloud.timers()[0] == 60 && cloud.states()[0] == ui::GroupState::Idle);
  cloud.startGroup(0);
  cloud.stepTimers();
  CHECK(cloud.timers()[0] == 59 && cloud.states()[0] == ui::GroupState::Out);
  CHECK(cloud.scaleA() == 1.0f);
  CHECK(cloud.scaleB() == (1.4f - 1.0f) * (1.0f / 5.0f) + 1.0f);
  for (int i = 0; i < 3; ++i) cloud.stepTimers();   // timer 56
  CHECK(cloud.timers()[0] == 56 && cloud.states()[0] == ui::GroupState::Out);
  cloud.stepTimers();   // timer 55: this tick's scale is still the swing's (60 - 55) / 5 = 1, and the group turns back
  CHECK(cloud.timers()[0] == 55 && cloud.states()[0] == ui::GroupState::Back);
  CHECK(cloud.scaleB() == (1.4f - 1.0f) * 1.0f + 1.0f);
  cloud.stepTimers();   // timer 54
  CHECK(cloud.scaleB() == (1.4f - 1.0f) * (54.0f / 55.0f) + 1.0f);
  for (int i = 0; i < 60; ++i) cloud.stepTimers();
  CHECK(cloud.timers()[0] == 0 && cloud.scaleB() == 1.0f);
  CHECK(cloud.streakAlpha()[0] == 0 && cloud.streakAlpha()[1] == 2);   // an idle group keeps the alpha the set-up gave it
  cloud.startGroup(4);   // the fifth part starts the fifth and sixth groups both
  CHECK(cloud.states()[4] == ui::GroupState::Out && cloud.states()[5] == ui::GroupState::Out && cloud.states()[3] == ui::GroupState::Idle);
}

// Streaks only for groups that have started; the settled points at the file place plus the drop, in the screen's pixels.
void streaksAndPoints() {
  ui::DotCloud cloud(dots(), constants());
  std::vector<view::LogoStreak> streaks;
  cloud.streaks(streaks);
  CHECK(streaks.empty());
  cloud.startGroup(1);
  for (int i = 0; i < 5; ++i) cloud.stepTimers();
  cloud.streaks(streaks);
  CHECK(streaks.size() == 2);
  CHECK(streaks[0].group == 1 && streaks[0].red == 10 + 20);
  // At the swing's top the far end is 1.4 times as far from the anchor as the dot (in sixteenths of a pixel, to the chip's truncation).
  const float dotX = 3000.0f + 400.0f;
  const float anchorX = 32768.0f - 0x6C00;
  CHECK(std::fabs(streaks[0].x2 * 16.0f - (anchorX + (dotX - anchorX) * 1.4f)) < 1.5f);
  CHECK(streaks[0].x1 == dotX / 16.0f);
  std::vector<view::LogoDotPoint> points;
  cloud.points(points);
  CHECK(points.size() == 12);
  CHECK(points[0].x == 3000.0f / 16.0f && points[0].y == (1700.0f + 0x68) / 8.0f);
  CHECK(ui::DotCloud::fogAt(0, 60) == 255 && ui::DotCloud::fogAt(60, 60) == 0 && ui::DotCloud::fogAt(1, 60) == 250);
}

// 0x2B8820 (mode 2, kind 1) and 0x2B8DE0: the delays are 8, 4, 0, 4, 8; a part turns for 60 ticks and then starts its group; the sharp letter fades over 60 ticks.
void parts() {
  ui::DotCloud cloud(dots(), constants());
  ui::LogoParts parts(constants());
  CHECK(parts.parts()[0].counter == -8 && parts.parts()[2].counter == 0 && parts.parts()[3].counter == -4);
  CHECK(parts.parts()[0].depth == -(60.0f + 8.0f) * 0.5f && parts.parts()[2].depth == -30.0f);
  CHECK(parts.parts()[0].angle == constants().partStartAngle);
  int finished[5] = {};
  for (int t = 0; t < 200; ++t) {
    parts.step(cloud);
    parts.advanceTick();
    for (int i = 0; i < 5; ++i)
      if (finished[i] == 0 && parts.parts()[static_cast<std::size_t>(i)].stage == ui::PartStage::Done) finished[i] = t + 1;
  }
  // Part 2 (no delay) turns on its first tick, and is done 60 ticks later; the others are 4 and 8 ticks behind.
  CHECK(finished[2] == 61 && finished[1] == 65 && finished[3] == 65 && finished[0] == 69 && finished[4] == 69);
  CHECK(parts.parts()[2].alpha == 0 && parts.parts()[2].counter == 60);
  CHECK(cloud.states()[0] != ui::GroupState::Idle && cloud.states()[5] != ui::GroupState::Idle);
}

view::LogoFrame run(ui::LogoScreen& screen, int n, std::vector<view::LogoFrame>* out = nullptr) {
  view::LogoFrame last;
  for (int i = 0; i < n; ++i) {
    last = screen.step({});
    if (out) out->push_back(last);
  }
  return last;
}

// The script: five ticks of load, wait, install, choice and set-up, then 141 + 122 + 62 ticks of picture and three of ending (the game's ticks 27 to 31, 32 to 172, 173 to 294, 295 to 356, 357 to 359).
void script() {
  ui::LogoScreen screen(dots(), constants());
  std::vector<view::LogoFrame> frames;
  run(screen, 5 + 141 + 122 + 62 + 3, &frames);
  auto first = [&](view::LogoPhase phase) {
    for (std::size_t i = 0; i < frames.size(); ++i)
      if (frames[i].phase == phase) return static_cast<int>(i);
    return -1;
  };
  auto count = [&](view::LogoPhase phase) {
    int n = 0;
    for (const auto& f : frames) n += f.phase == phase;
    return n;
  };
  CHECK(first(view::LogoPhase::BuildUp) == 5 && count(view::LogoPhase::BuildUp) == 141);
  CHECK(first(view::LogoPhase::Settled) == 146 && count(view::LogoPhase::Settled) == 122);
  CHECK(first(view::LogoPhase::FadeOut) == 268 && count(view::LogoPhase::FadeOut) == 62);
  CHECK(first(view::LogoPhase::Ending) == 330 && count(view::LogoPhase::Ending) == 3);
  CHECK(!frames[3].loadNext && frames[4].loadNext);   // the set-up tick starts the next phase's load
  CHECK(!frames[331].done && frames[332].done);
  // The sound (playtest 1.3): the jingle at the install step (tick 2: 0x2B7870's 0x2B78D0), the release at state 2's first step (tick 330: 0x2B7650), nothing else.
  std::size_t calls = 0;
  for (const auto& f : frames) calls += f.sounds.size();
  CHECK(calls == 2);
  CHECK(frames[2].sounds.size() == 1 && frames[2].sounds[0] == view::LogoSound::Jingle);
  CHECK(frames[330].sounds.size() == 1 && frames[330].sounds[0] == view::LogoSound::Release);
  // The build-up: the black cover fades over the first twenty ticks, the glow is on throughout, PRODUCED BY comes in over its last ten.
  CHECK(frames[5].cover == 128 && frames[5].glow && frames[5].glowAlpha == 32);
  CHECK(frames[5 + 20].cover == 0 && frames[5 + 19].cover == 6);   // (20 - 19) * 5 * 128 / 100
  CHECK(!frames[5 + 129].produced && frames[5 + 130].produced && frames[5 + 130].producedSprite.colour == 0x00808080u);
  CHECK(frames[5 + 140].producedSprite.colour == 0x80808080u);
  CHECK(frames[5 + 140].parts[0].model == false && frames[5 + 140].parts[0].spriteCount == 3);
  CHECK(frames[5].parts[0].model && frames[5].streaks.empty());
  // The settled picture: every dot, full fog, PRODUCED BY at full alpha; then the fade's ramp 255 * (60 - n) / 60 and the sprite's alpha 128 * (60 - n) / 60.
  CHECK(frames[146].dots.size() == 12 && frames[146].dotFog == 255 && frames[200].streaks.empty());
  CHECK(frames[268].dotFog == 255 && frames[269].dotFog == 255 && frames[270].dotFog == 250);
  CHECK(frames[269 + 60].dotFog == 0 && frames[269 + 60].producedSprite.colour == 0x00808080u);
  CHECK(frames[269 + 30].producedSprite.colour == ((64u << 24) | 0x808080u));
}

// The wait step holds until the caller says the file is there, and the last step holds until the next load is ready.
void waits() {
  ui::LogoScreen screen(dots(), constants());
  ui::LogoInput input;
  input.dataReady = false;
  for (int i = 0; i < 6; ++i) screen.step(input);
  CHECK(screen.stepNow() == ui::LogoStep::Wait);
  input.dataReady = true;
  screen.step(input);
  CHECK(screen.stepNow() == ui::LogoStep::Install);
  ui::LogoScreen late(dots(), constants());
  run(late, 5 + 141 + 122 + 62 + 2);
  ui::LogoInput notReady;
  notReady.nextLoadReady = false;
  for (int i = 0; i < 10; ++i) CHECK(!late.step(notReady).done);
  CHECK(late.step({}).done);
}

}  // namespace

int main() {
  lerp();
  timers();
  streaksAndPoints();
  parts();
  script();
  waits();
  if (g_failures == 0) std::printf("ui_logo_unit: ok\n");
  return g_failures == 0 ? 0 : 1;
}
