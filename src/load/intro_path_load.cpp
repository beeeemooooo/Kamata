#include "load/intro_path_load.h"

#include <bit>
#include <string>
#include <tuple>
#include <utility>

#include "assets/camera_path_selector.h"

namespace kamata::load {
namespace {

// The two enums number the five kinds alike; the conversion is by name, so that a kind added to one and not the other stops the build here.
static_assert(static_cast<int>(assets::CameraPointKind::Car) == static_cast<int>(sim::IntroPointKind::Car) && static_cast<int>(assets::CameraPointKind::CarTurned) == static_cast<int>(sim::IntroPointKind::CarTurned) &&
                  static_cast<int>(assets::CameraPointKind::Absolute) == static_cast<int>(sim::IntroPointKind::Absolute) && static_cast<int>(assets::CameraPointKind::Course) == static_cast<int>(sim::IntroPointKind::Course) &&
                  static_cast<int>(assets::CameraPointKind::CourseOfCar) == static_cast<int>(sim::IntroPointKind::CourseOfCar),
              "the camera-path reader's point kinds and the simulation's are the game's five, numbered alike");
sim::IntroPointKind kindOf(assets::CameraPointKind kind) { return static_cast<sim::IntroPointKind>(static_cast<std::uint8_t>(kind)); }

sim::IntroKeyframe keyframeOf(const assets::CameraKeyframe& key) { return {kindOf(key.eyeKind), kindOf(key.targetKind), key.eye, key.target}; }

sim::ShotEffects effectsOf(const assets::CameraEffects& fx) {
  sim::ShotEffects out;
  out.autoFocal = fx.autoFocal();
  out.depthOfField = fx.depthOfField();
  out.shake = fx.shake();
  out.shakeLevel = fx.shakeLevel();
  out.addDistance = fx.addsDistance();
  out.scaled = fx.scaled();
  out.notice = fx.notice();
  out.noticeLevel = static_cast<std::int32_t>(fx.noticeLevel());
  out.roundTrips = static_cast<std::int32_t>(fx.roundTrips());
  out.focalPerDistance = fx.k;
  out.focalMin = fx.min;
  out.focalMax = fx.max;
  out.rect = fx.rect;
  return out;
}

}  // namespace

core::Outcome<assets::CameraPath> readRaceCameraPath(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, const RaceSelection& selection, const EntryReader& readEntry) {
  using Result = core::Outcome<assets::CameraPath>;
  const auto selector = assets::readCameraPathSelector(image, release);
  if (!selector.ok()) return Result::failure("the camera path selector: " + selector.error);
  const std::uint32_t entry = selector.value.entryOf(selection.group, selection.courseSub, selection.reverse ? 1 : 0);
  const auto bytes = readEntry(entry);
  if (!bytes.ok()) return Result::failure("the camera path (entry " + std::to_string(entry) + "): " + bytes.error);
  auto path = assets::parseCameraPath(bytes.value);
  if (!path.ok()) return Result::failure("the camera path (entry " + std::to_string(entry) + "): " + path.error);
  return path;
}

namespace {

sim::PathShot shotOf(const assets::CameraShot& shot) {
  sim::PathShot made;
  made.moving = shot.moving;
  made.from = keyframeOf(shot.from);
  made.to = keyframeOf(shot.to);
  made.nodeHint = shot.nodeHint;
  made.easeA = shot.easeA;
  made.easeB = shot.easeB;
  if (shot.effects) made.effects = effectsOf(*shot.effects);
  return made;
}

}  // namespace

core::Outcome<sim::IntroPath> loadIntroPath(const assets::CameraPath& path) {
  using Result = core::Outcome<sim::IntroPath>;
  if (path.intro.empty()) return Result::failure("the camera path has no intro shots (every file of the disc has five), so the race would never leave its flyover");
  sim::IntroPath out;
  out.shots.reserve(path.intro.size());
  for (const assets::CameraIntroShot& entry : path.intro) {
    sim::IntroEntry made;
    made.shot = shotOf(entry.shot);
    made.duration = entry.duration;
    made.endFrame = entry.endFrame;
    out.shots.push_back(made);
  }
  return Result::success(std::move(out));
}

core::Outcome<sim::DemoPath> loadDemoPath(const assets::CameraPath& path) {
  using Result = core::Outcome<sim::DemoPath>;
  static_assert(std::tuple_size_v<decltype(assets::CameraPath::demo)> == sim::kDemoSections, "the file has the three demo sections the simulation reads");
  sim::DemoPath out;
  for (std::size_t section = 0; section < sim::kDemoSections; ++section) {
    if (path.demo[section].empty()) return Result::failure("the camera path's section " + std::to_string(section + 1) + " has no shots (every file of the disc has some), so the demo camera has nothing to pick");
    out.sections[section].reserve(path.demo[section].size());
    for (const assets::CameraNodeShot& entry : path.demo[section]) {
      sim::DemoEntry made;
      made.firstNode = entry.highNode;
      made.lastNode = entry.lowNode;
      made.shot = shotOf(entry.shot);
      if (entry.shot.moving) made.span = std::bit_cast<float>(entry.shot.tailWord);
      out.sections[section].push_back(made);
    }
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::load
