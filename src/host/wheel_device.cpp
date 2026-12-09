#include "host/wheel_device.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace kamata::host {

namespace {

constexpr std::uint8_t kCentre = 0x80;

float clamp(float value, float low, float high) { return value < low ? low : value > high ? high : value; }

std::string lowered(std::string_view text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

template <std::size_t N>
bool containsAny(const std::string& text, const char* const (&words)[N]) {
  for (const char* word : words)
    if (text.find(word) != std::string::npos) return true;
  return false;
}

// The raw axis as a fraction of its calibrated travel: `centre` is 0, and each side is scaled by its own span, so a
// wheel whose sensor does not reach the ends still uses the whole steering byte. 0 when the span is empty.
float calibratedAxis(std::int32_t raw, int min, int max, int centre) {
  min = std::min(min, max - 1);
  centre = std::clamp(centre, min, max);
  const int span = raw >= centre ? max - centre : centre - min;
  return span > 0 ? clamp(static_cast<float>(raw - centre) / static_cast<float>(span), -1.0f, 1.0f) : 0.0f;
}

// The hand wheel's physical angle, -1..1: the calibration and the player's invert flag, but not the dead zone, the
// range or the linearity, which shape the game's steering byte rather than say where the wheel is. The force
// feedback's centring spring reads this, so a short wheel range or a steering curve does not change its strength.
float physicalAxis(std::int32_t raw, const WheelConfig& config) {
  const float value = calibratedAxis(raw, config.steeringMin, config.steeringMax, config.steeringCentre);
  return config.invertSteering ? -value : value;
}

// The steering reading as -1..1: the calibration, the range, the dead zone removed, then the player's linearity
// curve applied. `linearity` 1 is the identity; another value keeps the sign.
float centredAxis(std::int32_t raw, const WheelConfig& config) {
  float value = calibratedAxis(raw, config.steeringMin, config.steeringMax, config.steeringCentre);
  value = clamp(value * clamp(config.range, 0.1f, 1.0f), -1.0f, 1.0f);
  const float deadzone = clamp(config.deadzone, 0.0f, 0.95f);
  if (std::fabs(value) <= deadzone) return 0.0f;
  value = std::copysign((std::fabs(value) - deadzone) / (1.0f - deadzone), value);
  const float linearity = clamp(config.linearity, 0.05f, 10.0f);
  if (linearity != 1.0f) value = std::copysign(std::pow(std::fabs(value), linearity), value);
  if (config.invertSteering) value = -value;
  return clamp(value, -1.0f, 1.0f);
}

// A pedal reading as 0..1 over its calibrated travel (the common pedal rests at -32768 and is full at 32767; a
// player who needs the other direction sets the invert flag). A span of zero is no pedal.
std::uint8_t pedalByte(std::int32_t raw, int min, int max, bool invert) {
  const int span = max - min;
  float value = span > 0 ? clamp(static_cast<float>(raw - min) / static_cast<float>(span), 0.0f, 1.0f) : 0.0f;
  if (invert) value = 1.0f - value;
  return static_cast<std::uint8_t>(std::lround(value * 255.0f));
}

}  // namespace

WheelAxes wheelAxesOf(const WheelReading& reading, const WheelConfig& config) {
  WheelAxes axes;
  if (!reading.present) return axes;
  const float steering = centredAxis(reading.steering, config);
  axes.steeringPosition = physicalAxis(reading.steering, config);
  axes.steering = static_cast<std::uint8_t>(std::lround(static_cast<float>(kCentre) + steering * 127.0f));
  if (reading.pedals) {
    axes.throttle = pedalByte(reading.throttle, config.throttleMin, config.throttleMax, config.invertThrottle);
    axes.brake = pedalByte(reading.brake, config.brakeMin, config.brakeMax, config.invertBrake);
  }
  return axes;
}

bool nameLooksLikeWheel(std::string_view name) {
  static const char* const kWords[] = {"wheel", "moza", "fanatec", "thrustmaster", "simucube", "simagic", "cammus", "asetek", "vrs", "direct drive", "logitech g"};
  return containsAny(lowered(name), kWords);
}

bool nameLooksLikePedals(std::string_view name) {
  static const char* const kWords[] = {"pedal", "sr-p", "srp", "load cell", "csl", "clubsport", "csv", "v3"};
  return containsAny(lowered(name), kWords);
}

}  // namespace kamata::host
