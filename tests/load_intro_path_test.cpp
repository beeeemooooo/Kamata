// `load::loadIntroPath` (src/load/intro_path_load.h): the intro section of a camera-path file as the simulation's shots, over a made-up file: the kinds, the keyframes, the timing and the ease words
// are copied, the effects record's shake and automatic focal switches are read, and an intro with no shots is refused (the race would never leave its flyover).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "check.h"
#include "load/intro_path_load.h"

using namespace kamata;

int g_failures = 0;

namespace {

assets::CameraIntroShot shotOf(std::uint16_t duration, std::uint16_t end, bool moving) {
  assets::CameraIntroShot s;
  s.duration = duration;
  s.endFrame = end;
  s.shot.moving = moving;
  return s;
}

void theShotsAreCopied() {
  assets::CameraPath path;
  assets::CameraIntroShot first = shotOf(170, 170, true);
  first.shot.from = {assets::CameraPointKind::Car, assets::CameraPointKind::Course, {1.0f, 2.0f, 3.0f, 500.0f}, {4.0f, 5.0f, 6.0f, 0.25f}};
  first.shot.to = {assets::CameraPointKind::CarTurned, assets::CameraPointKind::CourseOfCar, {7.0f, 8.0f, 9.0f, 900.0f}, {10.0f, 11.0f, 12.0f, 0.5f}};
  first.shot.nodeHint = 1380.5f;
  first.shot.easeA = 0.5f;
  first.shot.easeB = -1.0f;
  assets::CameraIntroShot second = shotOf(154, 324, false);
  second.shot.from.eyeKind = second.shot.from.targetKind = assets::CameraPointKind::Absolute;
  assets::CameraEffects effects;
  effects.flags = 0x1 | 0x2 | 0x4;   // the automatic focal length, the depth of field and the shake
  effects.options = 0x1 | (2 << 1) | 0x10;   // add the distance, two round trips, scaled
  effects.k = 0.5f;
  effects.min = 10.0f;
  effects.max = 20.0f;
  effects.rect = {1.0f, 2.0f, 3.0f, 4.0f};
  second.shot.effects = effects;
  path.intro = {first, second};

  const auto made = load::loadIntroPath(path);
  CHECK(made.ok() && made.value.shots.size() == 2);
  const sim::IntroEntry& ea = made.value.shots[0];
  const sim::PathShot& a = ea.shot;
  CHECK(ea.duration == 170 && ea.endFrame == 170 && a.moving && a.nodeHint == 1380.5f && a.easeA == 0.5f && a.easeB == -1.0f);
  CHECK(a.from.eyeKind == sim::IntroPointKind::Car && a.from.targetKind == sim::IntroPointKind::Course && a.to.eyeKind == sim::IntroPointKind::CarTurned && a.to.targetKind == sim::IntroPointKind::CourseOfCar);
  CHECK(a.from.eye.w == 500.0f && a.from.target.w == 0.25f && a.to.eye.x == 7.0f && a.to.target.z == 12.0f);
  CHECK(!a.effects);
  const sim::IntroEntry& eb = made.value.shots[1];
  const sim::PathShot& b = eb.shot;
  CHECK(eb.duration == 154 && eb.endFrame == 324 && !b.moving && b.from.eyeKind == sim::IntroPointKind::Absolute && b.effects);
  const sim::ShotEffects& fx = *b.effects;
  CHECK(fx.autoFocal && fx.depthOfField && fx.shake && fx.addDistance && fx.scaled && fx.roundTrips == 2);
  CHECK(fx.focalPerDistance == 0.5f && fx.focalMin == 10.0f && fx.focalMax == 20.0f && fx.rect[0] == 1.0f && fx.rect[3] == 4.0f);
}

void anIntroWithNoShotsIsRefused() {
  const auto made = load::loadIntroPath(assets::CameraPath{});
  CHECK(!made.ok() && made.error.find("no intro shots") != std::string::npos);
}

// `load::loadDemoPath`: sections 1 to 3 as entries with their node range, the shot, the moving shots' span (+0x54, kept by the reader as a word) and the effects record's demo switch and level.
void theDemoSectionsAreCopied() {
  assets::CameraPath path;
  for (std::size_t section = 0; section < path.demo.size(); ++section) {
    assets::CameraNodeShot entry;
    entry.highNode = static_cast<std::uint16_t>(100 + section);
    entry.lowNode = static_cast<std::uint16_t>(90 + section);
    entry.shot.moving = section != 1;
    entry.shot.nodeHint = 2.5f;
    entry.shot.easeA = 0.5f;
    const float span = 2.25f;
    std::memcpy(&entry.shot.tailWord, &span, sizeof span);
    path.demo[section].push_back(entry);
  }
  assets::CameraEffects effects;
  effects.flags = 0x2 | 0x100;                 // the depth of field and the demo's switch
  effects.options = (2 << 12) | (3 << 1);      // the level 2, three round trips
  path.demo[2][0].shot.effects = effects;
  const auto made = load::loadDemoPath(path);
  CHECK(made.ok());
  const sim::DemoEntry& a = made.value.sections[0][0];
  CHECK(a.firstNode == 100 && a.lastNode == 90 && a.shot.moving && a.shot.nodeHint == 2.5f && a.shot.easeA == 0.5f && a.span == 2.25f);
  CHECK(made.value.sections[1][0].firstNode == 101 && !made.value.sections[1][0].shot.moving && made.value.sections[1][0].span == 0.0f);   // a shot that does not move has no span
  const sim::DemoEntry& c = made.value.sections[2][0];
  CHECK(c.firstNode == 102 && c.shot.effects && c.shot.effects->notice && c.shot.effects->noticeLevel == 2 && c.shot.effects->depthOfField && c.shot.effects->roundTrips == 3);
  CHECK(!a.shot.effects);
  path.demo[1].clear();
  const auto refused = load::loadDemoPath(path);
  CHECK(!refused.ok() && refused.error.find("section 2") != std::string::npos);
}

}  // namespace

int main() {
  theShotsAreCopied();
  anIntroWithNoShotsIsRefused();
  theDemoSectionsAreCopied();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("load intro path: ok\n");
  return 0;
}
