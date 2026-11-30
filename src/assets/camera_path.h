#pragma once
// A camera-path file (docs/formats/CAMERA_PATH.md): the keyframes the game's flyover camera plays (the intro of a race, section 0) and the camera of the demo and of the replay (sections 1 to 3),
// read from one archive entry as plain values. The file holds shots, each a timed blend of two keyframes; this header says what a shot holds, not how a camera plays it (that is the sim's).
// The file's offsets are resolved to values here and none is kept. Which entry a race plays is `camera_path_selector.h`'s.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "core/outcome.h"
#include "core/vec4.h"

namespace kamata::assets {

// What a keyframe's point is relative to (docs/formats/CAMERA_PATH.md 3). The game's jump table treats a kind past 4 as Absolute; the reader refuses it instead, which the disc never needs.
enum class CameraPointKind : std::uint8_t {
  Car = 0,         // the car's position plus the point
  CarTurned = 1,   // the point turned by the car's matrix, plus the car's position
  Absolute = 2,    // the point as it is
  Course = 3,      // the point is (node, height, lateral): a place on the course by node number and side
  CourseOfCar = 4  // as Course, with the node number counted from the car's own node and fraction
};

// One end of a shot: where the eye and the target are, the focal length and the roll. `eye.w` is the focal length and `target.w` the roll (the game keeps them in the points' fourth lanes).
struct CameraKeyframe {
  CameraPointKind eyeKind = CameraPointKind::Absolute;
  CameraPointKind targetKind = CameraPointKind::Absolute;
  core::Vec4 eye;
  core::Vec4 target;
};

// The record a shot of kind 2 or 3 ends with (docs/formats/CAMERA_PATH.md 5): the depth of field's constants and the shake's switch. The words are kept as the file has them; the bits the
// flyover's passes read have accessors.
struct CameraEffects {
  std::uint16_t flags = 0;    // bit 0 auto focal, bit 1 depth of field on, bit 2 shake
  std::uint16_t options = 0;  // bit 0 add d, bits 1 to 3 trips, bit 4 scaled, bits 8 to 10 the shake's level
  float k = 0.0f, min = 0.0f, max = 0.0f;
  std::array<float, 4> rect{};

  bool autoFocal() const { return (flags & 1) != 0; }
  bool depthOfField() const { return (flags & 2) != 0; }
  bool shake() const { return (flags & 4) != 0; }
  std::uint32_t shakeLevel() const { return (options >> 8) & 7; }
  bool addsDistance() const { return (options & 1) != 0; }      // the depth of field's rectangle is moved out by the eye's distance to the target
  std::uint32_t roundTrips() const { return (options >> 1) & 7; } // the depth of field's passes over the picture
  bool scaled() const { return (options & 0x10) != 0; }          // the rectangle is scaled by the eye's distance and the focal length first
  bool notice() const { return (flags & 0x100) != 0; }           // the demo's: the step stores a byte for the sound driver (0x2429D0)
  std::uint32_t noticeLevel() const { return (options >> 12) & 3; }  // the number that byte takes, less one
};

// A shot: one keyframe, or a blend from one to another over the shot's length by an eased parameter. A shot that does not move has `from == to` and no ease.
struct CameraShot {
  bool moving = false;
  CameraKeyframe from, to;
  float nodeHint = 0.0f;    // the course node the camera first looks for its place from (a float, as the file has it)
  float easeA = 0.0f, easeB = 0.0f;
  std::uint32_t tailWord = 0;   // the file's last header word of the shot, kept as the file has it: a moving shot's +0x54 (a float 2.0 to 2.8: the demo camera's span for the shot's blend; the flyover does not read it) or a static shot's +0xC (read by no camera)
  std::optional<CameraEffects> effects;
};

// The shot's kind as the file numbers it: bit 0 the shot moves, bit 1 it has the effects record (docs/formats/CAMERA_PATH.md 2).
inline std::uint32_t shotKindOf(const CameraShot& shot) { return (shot.moving ? 1u : 0u) + (shot.effects ? 2u : 0u); }

// A shot of the intro (section 0): how long it plays and the frame it ends on (the running total of the lengths, which the game searches).
struct CameraIntroShot {
  std::uint16_t duration = 0;
  std::uint16_t endFrame = 0;
  CameraShot shot;
};

// A shot of the demo's and the replay's camera (sections 1 to 3): the range of course nodes it is used in, from the higher node number to the lower (a range may wrap the ring).
struct CameraNodeShot {
  std::uint16_t highNode = 0;
  std::uint16_t lowNode = 0;
  CameraShot shot;
};

struct CameraPath {
  std::vector<CameraIntroShot> intro;
  std::array<std::vector<CameraNodeShot>, 3> demo;  // sections 1 to 3
};

// Reads one camera-path file (the unpacked entry). Fails, saying what is wrong, for: a section count that is not 4; a section offset that does not rise or that lies outside the file; a section whose
// magic is not "CAm", whose size is not the distance to the next section (the last: to the end of the file), whose records do not start at 16, or whose records or shots lie outside it, or one of whose records is not numbered by its place;
// a shot kind above 3, a point kind above 4 or a float that is not finite. Every check past the section table is ours: the game trusts its files.
core::Outcome<CameraPath> parseCameraPath(std::span<const std::uint8_t> file);

}  // namespace kamata::assets
