#pragma once
// A PC steering wheel as the host's input device, beside the keyboard and the gamepad (`control_state.h`): the
// device's raw axes (`WheelReading`), the player's mapping of them (`WheelConfig`), and the pad bytes the game's
// scheme 3 reads (`WheelAxes`). SDL stays in `live/window.cpp`, which opens the joysticks and fills a reading; this
// file is pure arithmetic so that the mapping is tested without a device.
//
// The wheel's steering is absolute: the game's own steering model (`sim/steering_angle.h`) rate-limits the angle,
// so the host does not add a second limiter. The pedals are read as analog axes 0..32767; a wheel with no pedals
// keeps the keyboard's or gamepad's pedals.
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace kamata::host {

// One tick of a wheel as the platform reports it. `steering` is centred at 0; a pedal's axis is -32768 at rest
// and 32767 at full travel for the common pedals (an inverted one is the other way round and says so in the config).
struct WheelReading {
  bool present = false;
  std::int32_t steering = 0;     // -32768..32767, 0 at centre
  std::int32_t throttle = -32768;
  std::int32_t brake = -32768;
  std::int32_t clutch = -32768;
  bool pedals = false;           // the throttle and the brake came from a pedal axis, not the keyboard/gamepad
};

// How the wheel is read. The defaults fit the owner's Moza R5 (axis 0 steering, a separate pedal box read on its
// axes 0 and 1). The values come from kamata.ini ([controls], host/player_settings.h); the KAMATA_WHEEL_* environment
// variables still win for a run (live/window.cpp).
struct WheelConfig {
  bool enabled = true;                  // off: no wheel, the keyboard and the gamepad only
  std::string deviceName;               // empty: the first wheel-like joystick; else a name substring (case-insensitive)
  std::string pedalDeviceName;          // empty: a pedal-like joystick is looked for; else a name substring
  int steeringAxis = 0;
  int throttleAxis = 0;
  int brakeAxis = 1;
  int clutchAxis = -1;                  // -1: none
  bool pedalsOnWheel = false;           // true: read the pedal axes from the wheel base itself
  bool invertSteering = false;
  bool invertThrottle = false;
  bool invertBrake = false;
  float deadzone = 0.0f;                // fraction of half the steering travel that is still centre (0: none)
  float linearity = 1.0f;               // 1 linear; above 1 softer near the centre, below 1 sharper
  float range = 1.0f;                   // the steering travel used, 0.1..1 (a short "wheel range")
  // The calibration the ini holds (`wheel_min`, `wheel_max`, `wheel_centre`, and each pedal's): the raw axis values
  // that mean full left/right (or a pedal's rest and full) and the wheel's centre. The defaults are the axis's whole
  // range as SDL reports it, which fits most wheels; the probe's `--watch` prints the values to put here.
  int steeringMin = -32768, steeringMax = 32767, steeringCentre = 0;
  int throttleMin = -32768, throttleMax = 32767;
  int brakeMin = -32768, brakeMax = 32767;
  // The wheel's buttons, by joystick index (-1: unmapped). The order is start, confirm, back, gear down, gear up,
  // view, look back, square, circle: the game's own controller page does not port wheel types, so the host maps them
  // (Phase 4). The settings menu's Buttons page learns an index by a press; the probe's --watch prints it too.
  std::array<int, 9> buttons{{-1, -1, -1, -1, -1, -1, -1, -1, -1}};
};

// The pad bytes scheme 3 reads: steering 0..255 with 0x80 at centre, throttle and brake 0..255. `steeringPosition`
// is the physical wheel angle (-1..1, 0 centre) after calibration and invert but before the dead zone, range and
// linearity that shape the byte: the force feedback's spring reads it, so an input curve does not change its strength.
struct WheelAxes {
  std::uint8_t steering = 0x80;
  float steeringPosition = 0.0f;
  std::uint8_t throttle = 0;
  std::uint8_t brake = 0;
};

// The scheme 3 bytes of a reading under `config`. A steering reading inside the dead zone, or no wheel at all,
// gives the centre byte. The pedals are 0 when the reading has none.
WheelAxes wheelAxesOf(const WheelReading& reading, const WheelConfig& config);

// Whether a device's name looks like a wheel base or a pedal box, for choosing and classifying the joysticks
// SDL lists (the same words the probe prints). A name is only a hint: the player can always name the device.
bool nameLooksLikeWheel(std::string_view name);
bool nameLooksLikePedals(std::string_view name);

}  // namespace kamata::host
