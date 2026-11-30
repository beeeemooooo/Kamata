#pragma once
// 0x20FFA8, the head: what one player's pad says to the race, from the pad record (0x90 bytes a player at 0x368380) and the setup
// record (0x5C bytes a player at 0x01DBFAF0) that says which of the pad's inputs drive what. It builds the pad word the car is driven by
// (pad_word.h: the steering in the low byte, the two pedal levels, two buttons), two extra bytes and, for one scheme, two signals kept in
// the pad record, and copies the word to the live pad word of the player unless the game holds the pads (a word at 0x01DC0150). A last
// step keeps two flags per player about the throttle (a press that reached level 5, and the press being held).
//
// The setup record holds five schemes of eight bytes (the setup's mode, a byte of the pad record, picks one): byte 0 names what steers,
// bytes 1 and 2 what drives the throttle and the brake, bytes 3 to 7 the buttons. The numbers are those of padInput (pad_input.h). The
// roles of the inputs are assumed from what the code does with them (an axis read as a stick, a number that is a button, a pressure).
// Pure functions of values; where the values live is in tests/v1/thunks/pad_controls_record.h.
#include <array>
#include <cstdint>
#include <optional>

#include "core/convert.h"
#include "sim/pad_input.h"
#include "sim/pad_word.h"

namespace kamata::sim {

inline constexpr std::uint32_t kPadSchemes = 5;
inline constexpr std::uint32_t kSchemeBytes = 8;
inline constexpr std::int32_t kNoPad = -1;             // the connection word of a pad that is not there
inline constexpr std::int32_t kAnalogPadKind = 0x6E;   // assumed: the report type of the pad the setup is meant for

using SchemeBytes = std::array<std::uint8_t, kSchemeBytes>;

// The setup of one player. The bytes after the schemes are the ranges the analog schemes scale by (each a dead zone and a full scale:
// rescaleAxis) and the rows of the tables of ranges the schemes that scale a pressure read.
struct PadSetup {
  std::array<SchemeBytes, kPadSchemes> schemes;
  std::uint32_t vibrationOff;  // 1: the player turned the vibration off (0x20F5C8)
  std::uint8_t steeringMode;   // padSteering's analog mode (pad_input.h)
  std::uint8_t throttleRow;    // scheme 2: 0 reads the throttle as a button, otherwise the 1-based row of the pressure table
  std::uint8_t brakeRow;       // the same for the brake
  std::uint8_t centre;         // scheme 3: the rest position of the steering stick
  std::uint8_t steerLower, steerUpper;
  std::uint8_t throttleLower, throttleUpper;
  std::uint8_t brakeLower, brakeUpper;
  std::uint32_t wheelLowerRow, wheelUpperRow;  // scheme 4: the entries of the two tables of the wheel's range
};

// The pad record's header and its two readings (the buttons held this tick and the ones that went down in it).
struct PadDevice {
  std::int32_t connection;  // kNoPad when there is no pad
  std::int32_t kind;
  std::uint32_t scheme;     // which scheme of the setup the pad is driven by; at kPadSchemes and over, none
  PadReading now, pressed;
};

// What the head makes of a pad.
struct PadControls {
  std::uint32_t word = 0;                       // the pad word (16 bits)
  std::array<std::uint8_t, 2> extras{};         // assumed: a button, and a strength
  std::optional<std::uint8_t> throttleSignal;   // scheme 2 only: the throttle's scaled value, kept in the pad record (+0x8C)
  std::optional<std::uint8_t> brakeSignal;      // and the brake's (+0x8D)
};

namespace pad_controls_detail {

inline constexpr std::uint32_t kRightStickX = 15, kRightStickY = 16, kLeftStickX = 17;  // inputs of padInput; the numbers 1 to 35
inline constexpr std::uint32_t kSteeringAxis = 19;     // scheme 3: the same byte as the first stick
inline constexpr std::uint32_t kWheel = 23;
inline constexpr std::uint32_t kStickCentre = 0x80;    // a stick at rest reads this
inline constexpr std::int32_t kStickDeadZone = 0x20;
inline constexpr std::int32_t kStickFullScale = 0x7F;
inline constexpr std::int32_t kPedalFullScale = 0x70;  // the stick as a pedal: dead zone as above, full scale here
inline constexpr std::uint32_t kButtonOffset = 0x15;   // scheme 2: a button is named by its input number plus this
inline constexpr std::uint16_t kFirstButton = 0x4000, kSecondButton = 0x8000;  // the pad word's buttons above the pedals
inline constexpr std::uint8_t kExtraStrength = 0x7F;
inline constexpr std::uint8_t kSteeringByPad = 0x1B;   // scheme 2: the steering padSteering gives
inline constexpr std::uint8_t kSteeringByButtons = 6;  // scheme 1: the steering from the left and right buttons
inline constexpr std::uint8_t kPedalAnalogFirst = 0x14, kPedalAnalogSecond = 0x16;  // scheme 3: the inputs that read the throttle's analog byte
inline constexpr std::uint8_t kBrakeAnalogFirst = 0x15, kBrakeAnalogEnd = 0x17;      // and the brake's: 0x15 and 0x16 (the original's asymmetry)
inline constexpr std::int32_t kButtonPedalSignal = 0xFF;  // scheme 2: the signal of a pedal read as a button, when pressed

// The pad's left and right buttons as an axis: both give nothing, right is the full positive reading, left the full negative one.
inline std::int32_t buttonAxis(const PadReading& reading) {
  constexpr std::uint16_t kBoth = kPadLeftButton | kPadRightButton;
  if ((reading.buttons & kBoth) == kBoth) return 0;
  return (reading.buttons & kPadRightButton) != 0 ? kStickFullScale : (reading.buttons & kPadLeftButton) != 0 ? -0x80 : 0;
}

// One player's decoding of the scheme his pad is set to.
template <class Tables>
class Decoder {
 public:
  Decoder(const PadDevice& pad, const PadSetup& setup, const Tables& tables) : pad_(pad), setup_(setup), tables_(tables) {}

  PadControls run() {
    switch (pad_.scheme) {
      case 0: steerByButtons(); buttonThrottle(); buttonBrake(); buttons(); break;
      case 1: schemeOne(); break;
      case 2: schemeTwo(); break;
      case 3: schemeThree(); break;
      case 4: steerByWheel(); buttonThrottle(); buttonBrake(); buttons(); break;
      default: break;
    }
    return out_;
  }

 private:
  const SchemeBytes& bytes() const { return setup_.schemes[pad_.scheme]; }
  std::int32_t now(std::uint32_t input) const { return padInput(pad_.now, input); }
  std::int32_t pressed(std::uint32_t input) const { return padInput(pad_.pressed, input); }
  static std::int32_t minusCentre(std::int32_t reading) { return core::subtractWrapped(reading, static_cast<std::int32_t>(kStickCentre)); }

  void setSteering(std::int32_t value) { out_.word = (out_.word & ~0xFFu) | (static_cast<std::uint32_t>(value) & 0xFFu); }
  // The pedals take the top three of the seven bits a scaled value has.
  void setThrottle(std::int32_t scaled) { out_.word = withThrottleLevel(out_.word, static_cast<std::uint32_t>(scaled) >> 4); }
  void setBrake(std::int32_t scaled) { out_.word = withBrakeLevel(out_.word, static_cast<std::uint32_t>(scaled) >> 4); }
  std::int32_t stickAxis(std::int32_t reading) const { return rescaleAxis(reading, kStickDeadZone, kStickFullScale); }

  // The inputs named by the scheme's bytes.
  void buttonThrottle() { if (now(bytes()[1]) != 0) out_.word |= kThrottleBits; }
  void buttonBrake() { if (now(bytes()[2]) != 0) out_.word |= kBrakeBits; }
  void buttons() {
    if (pressed(bytes()[3]) != 0) out_.word |= kFirstButton;
    if (pressed(bytes()[4]) != 0) out_.word |= kSecondButton;
    if (pressed(bytes()[5]) != 0) out_.extras[0] = 1;
    if (now(bytes()[6]) != 0) out_.extras[1] = kExtraStrength;
    if (now(bytes()[7]) != 0) out_.extras[1] = kExtraStrength;
  }

  // Scheme 0.
  void steerByButtons() { setSteering(padSteering(pad_.now, 0, [this](std::uint32_t row) { return tables_.steering(row); })); }

  // Scheme 4: the wheel's position against its own range.
  void steerByWheel() {
    setSteering(rescaleAxis(now(kWheel), tables_.wheelLower(setup_.wheelLowerRow), tables_.wheelUpper(setup_.wheelUpperRow)));
  }

  enum class Pedal { Throttle, Brake };
  void setPedal(Pedal pedal, std::int32_t scaled) { pedal == Pedal::Throttle ? setThrottle(scaled) : setBrake(scaled); }
  void buttonPedal(Pedal pedal) { pedal == Pedal::Throttle ? buttonThrottle() : buttonBrake(); }

  // The right stick's vertical axis as a pedal: pushed up (a reading under the centre) is the throttle, pulled down the brake; the other
  // way gives nothing. The scaled value is returned when the pedal was set.
  std::optional<std::int32_t> stickPedal(Pedal pedal) {
    const std::int32_t reading = now(kRightStickY);
    const bool pushedUp = reading < static_cast<std::int32_t>(kStickCentre);
    if (pushedUp != (pedal == Pedal::Throttle)) return std::nullopt;
    const std::int32_t offset = pedal == Pedal::Throttle ? core::subtractWrapped(kStickFullScale, reading) : minusCentre(reading);
    const std::int32_t scaled = rescaleAxis(offset, kStickDeadZone, kPedalFullScale);
    setPedal(pedal, scaled);
    return scaled;
  }

  // Scheme 1: the steering from the buttons or a stick, the pedals from the right stick or buttons.
  void schemeOne() {
    const std::uint8_t source = bytes()[0];
    std::int32_t axis = 0;
    if (source == kSteeringByButtons) axis = buttonAxis(pad_.now);
    else if (source == kRightStickX || source == kLeftStickX) axis = minusCentre(now(source));
    setSteering(stickAxis(axis));
    for (const Pedal pedal : {Pedal::Throttle, Pedal::Brake}) {
      if (bytes()[pedal == Pedal::Throttle ? 1 : 2] == kRightStickY) stickPedal(pedal);
      else buttonPedal(pedal);
    }
    buttons();
  }

  // Scheme 2: the steering by the first byte, the pedals from the stick, from a pressure or from a button; the pedals' scaled values are
  // kept as signals.
  void schemeTwo() {
    const std::uint8_t source = bytes()[0];
    const auto steering = [this](std::uint32_t row) { return tables_.steering(row); };
    if (source == kLeftStickX) {
      setSteering(padSteering(pad_.now, setup_.steeringMode, steering));
      const std::int32_t axis = stickAxis(minusCentre(now(kLeftStickX)));
      if (axis != 0) setSteering(axis);
    } else if (source == kRightStickX) {
      setSteering(stickAxis(minusCentre(now(kRightStickX))));
    } else if (source == kSteeringByPad) {
      setSteering(padSteering(pad_.now, setup_.steeringMode, steering));
    }
    const std::optional<std::int32_t> throttle = pedalTwo(Pedal::Throttle, bytes()[1], setup_.throttleRow);
    const std::optional<std::int32_t> brake = pedalTwo(Pedal::Brake, bytes()[2], setup_.brakeRow);
    if (throttle) out_.throttleSignal = static_cast<std::uint8_t>(*throttle);
    if (brake) out_.brakeSignal = static_cast<std::uint8_t>(*brake);
    buttons();
  }

  std::optional<std::int32_t> pedalTwo(Pedal pedal, std::uint8_t source, std::uint8_t row) {
    if (source == kRightStickY) return stickPedal(pedal);
    if (row != 0) {
      const AxisRange range = tables_.pressure(row - 1u);
      const std::int32_t scaled = rescaleAxis(halveTowardZero(now(source)), range.lower, range.upper);
      setPedal(pedal, scaled);
      return scaled;
    }
    const std::uint32_t bits = pedal == Pedal::Throttle ? kThrottleBits : kBrakeBits;
    if (now(static_cast<std::uint32_t>(core::subtractWrapped(source, static_cast<std::int32_t>(kButtonOffset)))) != 0) out_.word |= bits;
    return (out_.word & bits) != 0 ? kButtonPedalSignal : 0;
  }

  // Scheme 3: the steering and pedals from the pad's analog bytes against the setup's ranges.
  void schemeThree() {
    setSteering(rescaleAxis(core::subtractWrapped(now(kSteeringAxis), setup_.centre), setup_.steerLower, setup_.steerUpper));
    const std::uint8_t throttle = bytes()[1], brake = bytes()[2];
    if (throttle == kPedalAnalogFirst || throttle == kPedalAnalogSecond) setThrottle(rescaleAxis(now(throttle), setup_.throttleLower, setup_.throttleUpper));
    else buttonThrottle();
    if (brake >= kBrakeAnalogFirst && brake < kBrakeAnalogEnd) setBrake(rescaleAxis(now(brake), setup_.brakeLower, setup_.brakeUpper));
    else buttonBrake();
    buttons();
  }

  const PadDevice& pad_;
  const PadSetup& setup_;
  const Tables& tables_;
  PadControls out_;
};

}  // namespace pad_controls_detail

// The two flags kept about the throttle of a player: `held` is set once the level has reached 5 and cleared when it falls to 0 (a level
// between stays as it was), `pressed` is set for the one tick in which it reached 5 with `held` clear.
struct PedalPress {
  std::int16_t held;
  std::int16_t pressed;
};

inline PedalPress pedalPress(std::uint32_t word, std::int16_t held) {
  constexpr std::uint32_t kPressedLevel = 5;
  PedalPress out{held, 0};
  const std::uint32_t level = throttleLevel(word);
  if (level >= kPressedLevel) {
    if (held == 0) out.pressed = 1;
    out.held = 1;
  } else if (level == 0) {
    out.held = 0;
  }
  return out;
}

// What the head leaves for a player: `controls` is zero unless the pad is there and set to a scheme; the pad word is `publish`ed to the
// live pad word only when the game does not hold the pads.
struct PadStep {
  PadControls controls;
  bool publish;
  PedalPress pedal;
};

// `tables` gives the ranges the schemes read: steering(row) the table of padSteering, pressure(row) the table of the pressure rows,
// wheelLower(index) and wheelUpper(index) the two tables of the wheel.
template <class Tables>
PadStep stepPad(const PadDevice& pad, const PadSetup& setup, const Tables& tables, bool padsHeld, std::int16_t pedalHeld) {
  PadStep out{};
  const bool decoded = pad.connection != kNoPad && pad.kind == kAnalogPadKind;
  if (decoded) {
    if (pad.scheme < kPadSchemes) out.controls = pad_controls_detail::Decoder<Tables>(pad, setup, tables).run();
    out.publish = !padsHeld;
    if (padsHeld) out.controls.extras = {};
  }
  out.pedal = pedalPress(out.controls.word, pedalHeld);
  return out;
}

}  // namespace kamata::sim
