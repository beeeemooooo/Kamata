#pragma once
// The pad driver's own work, what the original's pad step (0x20EDA8, once at the top of every tick before the race's handler) leaves in a player's pad record
// from the sample the host gives (pad_sample.h) and in the race's words (docs/behaviour/pads.md 4). Three functions of it are ported: the record's history
// (0x20FA88: the buttons that went down, the wheel's position), the pad word from the setup (0x20FFA8, pad_controls.h) and the vibration's envelope (0x20F5C8).
// Not ported, because they are the console's controller library and not the game: the polling of the device and its state machine (0x20EDA8 over the SDK calls
// 0x2C6430, 0x2C63A8, 0x2C6588, 0x2C6790, 0x2C6978), the pad of type 4's own bookkeeping (0x20F8B8) and the actuator's output (0x20F478). What the state machine
// leaves in a record that is plugged in and ready is the presented pad of `presentPad`; the host's input layer is what plays that part in Kamata.
#include <cstdint>
#include <string>

#include "sim/pad_data.h"
#include "sim/pad_record.h"
#include "sim/pad_sample.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// The state of a ready device's driver (the original's +0xC, read as `kAnalogPadKind` by the head), the mode the original leaves a ready pad in
// (`Pad::connection`, +0x10) and whether the pad can vibrate (+0x42): the values the state machine leaves for the controllers the recordings had. `kPresentedMode`
// and `kPresentedVibration` are measured on the recording (the owner's race, one analog pad: all ticks), not read from the game's code: a stand-in the host may
// change for another controller (docs/behaviour/pads.md 4.2).
inline constexpr std::int32_t kPresentedKind = 0x6E, kPresentedMode = 4;
inline constexpr std::uint16_t kPresentedVibration = 1;

inline constexpr std::uint32_t kWheelType = 4;  // the type whose first two analog bytes are a position

// 0x20EDA8, for a player with no controller: the record is cleared and the mode and type words are minus one.
inline void clearPad(Pad& pad) {
  pad = Pad{};
  pad.connection = -1;
  pad.scheme = 0xFFFFFFFFu;
}

// A plugged-in controller: the buttons are shifted (the original keeps last tick's beside this tick's), the sample's buttons and analog bytes are stored, the
// device words are the presented ones, and the record's history is made (0x20FA88: the buttons that went down, and for the wheel its position).
inline void presentPad(Pad& pad, const PadSample& sample) {
  pad.kind = kPresentedKind;
  pad.connection = kPresentedMode;
  pad.scheme = sample.type;
  pad.vibrationReady = kPresentedVibration;
  pad.lastButtons = pad.buttons;
  pad.buttons = sample.buttons;
  pad.analog = sample.analog;
  pad.pressedButtons = static_cast<std::uint16_t>(pad.buttons & ~pad.lastButtons);
  if (pad.scheme == kWheelType) pad.wheel = static_cast<std::int16_t>(static_cast<std::uint16_t>(pad.analog[0]) + static_cast<std::int16_t>(static_cast<std::uint16_t>(pad.analog[1]) << 8));
}

// 0x20F5C8: the level the vibration channel holds falls by eight a tick; while a channel mode is selected and the pad can vibrate the mode's pattern raises the
// small and the large level to the step's (compared as signed bytes, as the original does), counts the step's ticks and goes on to the next step; the step after
// the last one ends the pattern. A pad the player turned the vibration off for, and a digital pad, holds no level.
inline void stepPadEnvelope(Pad& pad, const PadData& data, bool vibrationOff) {
  constexpr std::uint8_t kFallPerTick = 8;
  pad.channelPeak = pad.channelPeak < kFallPerTick ? 0 : static_cast<std::uint8_t>(pad.channelPeak - kFallPerTick);
  if (pad.channelMode != 0 && pad.vibrationReady != 0) {
    if (pad.channelMode > kVibrationModes) throw SimFault("pad vibration: a channel mode beyond the four patterns (" + std::to_string(pad.channelMode) + ")");
    const std::vector<VibrationStep>& pattern = data.vibration[pad.channelMode - 1u];
    if (pattern.empty()) throw SimFault("pad vibration: SimData holds no vibration patterns (load::loadPadData fills SimData::pad)");
    const std::size_t at = pad.channelSecondCount;
    if (at + 1 >= pattern.size()) throw SimFault("pad vibration: a step beyond the end of the pattern");
    const VibrationStep& step = pattern[at];
    if (static_cast<std::int32_t>(pad.channelSmall) < step.small) pad.channelSmall = static_cast<std::uint8_t>(step.small);
    if (static_cast<std::int32_t>(pad.channelPeak) < step.large) pad.channelPeak = static_cast<std::uint8_t>(step.large);
    pad.channelFirstCount = static_cast<std::uint16_t>(pad.channelFirstCount + 1);
    if (!(static_cast<std::int16_t>(pad.channelFirstCount) < step.duration)) {
      pad.channelSecondCount = static_cast<std::uint16_t>(pad.channelSecondCount + 1);
      if (pattern[at + 1].duration < 0) {
        pad.channelMode = 0;
        pad.channelSmall = 0;
        pad.channelPeak = 0;
      }
    }
  }
  // The original's test of a ready digital pad; `kind` is the presented one whenever the driver calls this, and the test stays as the original has it.
  if (vibrationOff || (pad.kind == kPresentedKind && pad.scheme == 0)) {
    pad.channelPeak = 0;
    pad.channelSmall = 0;
  }
}

}  // namespace kamata::sim
