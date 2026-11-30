#pragma once
// The camera path of the race-start flyover as the simulation plays it (docs/formats/CAMERA_PATH.md; docs/behaviour/intro-camera.md): the shots of the race's camera-path file, each a
// timed blend of two keyframes, as plain values. `load::loadIntroPath` makes it from the file (`assets::CameraPath`; `sim` never includes `assets`). The camera's pose reads the keyframes; the effects record of a shot (the depth of field, F5) is beside them.
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/vec4.h"

namespace kamata::sim {

// What a keyframe's point is relative to (0x242750's jump table): the car's position plus the point, the point turned by the car's matrix plus the car's position, the point as it is, a place
// on the course by node number and lateral offset, and the same counted from the car's own node.
enum class IntroPointKind : std::uint8_t { Car = 0, CarTurned = 1, Absolute = 2, Course = 3, CourseOfCar = 4 };

// One end of a shot. `eye.w` is the focal length and `target.w` the roll (the game keeps them in the points' fourth lanes).
struct IntroKeyframe {
  IntroPointKind eyeKind = IntroPointKind::Absolute;
  IntroPointKind targetKind = IntroPointKind::Absolute;
  core::Vec4 eye;
  core::Vec4 target;
};

// The effects record of a shot of kind 2 or 3 (0x2429D0's input; docs/formats/CAMERA_PATH.md 5): what a shot does besides posing the camera. The focal length it may set itself (from the eye's distance to the
// target), the depth of field's rectangle (the far band's start and length, the near band's start and length, in the camera's own units) and its round trips, and the shake, which is F6's.
struct ShotEffects {
  bool autoFocal = false;       // the focal length is the distance times `focalPerDistance`, held between `focalMin` and `focalMax`
  bool depthOfField = false;    // the depth of field is on this shot
  bool shake = false;           // the camera shakes (shot_shake.h)
  std::uint32_t shakeLevel = 0; // how much (0 to 7: the options word's bits 8 to 10), which the shake scales the target's jitter by (the level plus one)
  bool addDistance = false;     // the rectangle's starts are moved out by the eye's distance to the target
  bool scaled = false;          // the rectangle is scaled by the distance and the focal length before that
  bool notice = false;          // the demo's: the record's switch (w0 bit 8) that lets the step store a byte for the sound driver (`demoShotNotice`, demo_camera.h); the flyover never stores it
  std::int32_t noticeLevel = 0; // the demo's: w1 bits 12 and 13, the number the byte takes, less one
  std::int32_t roundTrips = 0;  // the depth of field's passes over the picture, 0 to 7
  float focalPerDistance = 0.0f, focalMin = 0.0f, focalMax = 0.0f;
  std::array<float, 4> rect{};  // far start, near start, far length, near length
};

// A shot of the camera path, as the flyover and the demo's camera both play it.
struct PathShot {
  bool moving = false;         // a shot that does not move is its `from` keyframe, copied
  IntroKeyframe from, to;
  float nodeHint = 0.0f;       // the course node the camera first looks for its place from
  float easeA = 0.0f, easeB = 0.0f;
  std::optional<ShotEffects> effects;   // the shot's effects record, when it has one (kinds 2 and 3)
};

// A shot of the flyover (section 0): how long it plays and the frame it ends on.
struct IntroEntry {
  std::int32_t duration = 0;   // ticks the shot plays
  std::int32_t endFrame = 0;   // the counter at which the next shot starts: the running total of the durations
  PathShot shot;
};

struct IntroPath {
  std::vector<IntroEntry> shots;   // in order of their end frames; never empty in a path the loader made (it refuses a file with no intro shots)
};

}  // namespace kamata::sim
