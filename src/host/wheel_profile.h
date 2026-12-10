#pragma once
// What the force feedback knows about a wheel base before it drives it: its drive (direct, belt, gear), the peak torque
// its maker publishes, its usual lock-to-lock, and the sign of its haptic axis when that has been measured. The
// defaults in `FfbTuning` were made on one ~5 Nm direct-drive base (a Moza R5); a profile scales them to another base
// so the balance between the components stays and only the strength changes, and it calms what a gear or belt
// drive does badly (a fast engine sine, a stiff friction on top of the drive's own).
//
// Pure data and arithmetic, so the table and the scaling are tested without a device. The SDL half
// (live/window.cpp) reads the vendor, product and name, measures the direction, and hands the result to the sender.
#include <cstdint>
#include <string_view>

#include "host/wheel_ffb.h"

namespace kamata::host {

enum class WheelDrive : std::uint8_t { DirectDrive, Belt, Gear };

struct WheelProfile {
  const char* label = "unknown wheel";   // for the log line
  bool known = false;                    // false: no entry matched; the ini's values are used as they are
  WheelDrive drive = WheelDrive::DirectDrive;
  // The maker's published peak at the rim, rounded up where a range is quoted: overestimating only makes the wheel
  // weaker than asked, underestimating makes it stronger. 0 keeps the ini's `device_peak_torque_nm`.
  float peakTorqueNm = 0.0f;
  float rotationDegrees = 0.0f;   // the usual lock-to-lock; 0 keeps the ini's `wheel_rotation_degrees`
  int sign = 0;                   // +1/-1 when this base's direction has been measured, 0 when it must be tested
};

// The profile of a base from SDL's vendor and product ids and its name (either may be missing: a 0 id, an empty name).
WheelProfile wheelProfileOf(std::uint16_t vendor, std::uint16_t product, std::string_view name);

// `base` (the ini's tuning) adjusted to `profile`: the peak and rotation replaced where the profile has them, the
// constant cap kept within the peak, the components scaled down for a base weaker than the reference, and the gear
// and belt drives' own adjustments. An unknown profile returns `base` unchanged.
FfbTuning tuningForWheel(const FfbTuning& base, const WheelProfile& profile);

// The torque a wheel whose direction is not known is limited to (Nm at the rim): a wrong sign turns the centring
// spring and the SAT into a push toward full lock, so they must stay gentle until the direction is set.
inline constexpr float kUnknownDirectionTorqueNm = 1.0f;
FfbTuning tuningForUnknownDirection(const FfbTuning& tuning);

// The sign the haptic level needs so a positive model torque turns the hand wheel toward a positive position, from a
// direction test: `positiveMove` is how far the steering axis moved (raw units) under a positive level, `negativeMove`
// under a negative one. Both must pass `threshold` and disagree in sign, or the test says nothing (0): a hand on the
// rim, a wheel against its stop or a base that ignored the effect. `invertSteering` is the player's steering invert,
// which flips the hand wheel's position against the axis.
int directionSignFromTest(int positiveMove, int negativeMove, int threshold, bool invertSteering);

}  // namespace kamata::host
