#pragma once
// What the race tells a pad to do (pad_record.h): the vibration channel (0x203F78 asks, 0x20F4C8 applies; pad_channel.h), the output (0x20F770) and
// the vibration a car asks of its player's pad (0x2115E0; pad_feedback.h). The fields are named in docs/behaviour/fields-pad.md.
#include <cstdint>

#include "sim/car_record.h"
#include "sim/constants/player.h"
#include "sim/pad_channel.h"
#include "sim/pad_feedback.h"
#include "sim/pad_record.h"

namespace kamata::sim {

// 0x20F4C8: one request on the channel (pad_channel.h). `request` is the 64-bit register it arrives in.
inline void applyPadChannel(Pad& pad, std::int64_t request, std::uint32_t level) {
  const PadChannelUpdate update = updatePadChannel(request, static_cast<std::uint8_t>(level), pad.channelPeak);
  if (update.raisePeak) pad.channelPeak = update.peak;
  if (!update.selectMode) return;
  pad.channelMode = static_cast<std::uint16_t>(update.mode);
  pad.channelFirstCount = pad.channelSecondCount = pad.channelThirdCount = 0;
}

// 0x203F78: a game event of `kind` and `level` asked of the channel, only while the game's mode is 2 or 3 and `silence` (the word that blocks pad
// output) is not 1.
inline void askPadChannel(Pad& pad, std::uint32_t gameMode, std::int32_t silence, std::int64_t kind, std::uint32_t level) {
  const PadChannelRequest request = requestPadChannel(gameMode, silence, kind, level);
  if (request.send) applyPadChannel(pad, request.request, request.level);
}

// 0x20F770: the vibration the pad is told to make.
inline void setPadOutput(Pad& pad, std::int32_t kind, std::int32_t strength) {
  pad.outputStrength = static_cast<std::uint8_t>(strength);
  pad.outputKind = static_cast<std::uint16_t>(kind);
}

// 0x2115E0: the vibration for a car, from its steering mode, its speed and the pad's steering byte. `steeringByte()` reads the first byte of the pad
// word the player's pad pointer names, and is asked only in the car's modes 0 and 1. A nonzero `silence` asks for no output, and so does a game mode
// of 4 or more. The stage reads the car and stores only the pad; the pad word the pointer names may be the car's own (the autopilot), which is why
// the car is read-only here (simstate.md 7.5).
template <class SteeringByte>
void stepPadVibration(Pad& pad, const Car& car, const PadVibrationTuning& tuning, std::int32_t gameMode, std::uint32_t silence,
                      SteeringByte steeringByte) {
  pad.outputEnabled = 1;
  PadFeedbackInputs in{};
  in.mode = car.pulseMode;
  if (in.mode <= 1) {
    in.steering = steeringByte();
    in.reference = static_cast<std::int32_t>(car.reference);
    in.scaleMode0 = tuning.scaleMode0;
    in.scaleMode1 = tuning.scaleMode1;
  }
  in.signal = car.speed;
  in.signalThreshold = tuning.signalThreshold;
  in.hasMotor = car.motor != 0;
  in.disabled = silence != 0;
  in.gameMode = gameMode;
  const PadFeedback out = padFeedback(in);
  setPadOutput(pad, out.kind, out.strength);
}

}  // namespace kamata::sim
