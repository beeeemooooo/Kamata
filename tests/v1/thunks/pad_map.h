#pragma once
// The field map of the pad record (sim/pad_record.h) in the original's block of 0x90 bytes a player (pad_fields.h). Only the members some function of
// the tree reads or writes are mapped; the rest of the block is the host's.
#include <array>

#include "car_map.h"
#include "field_map.h"
#include "pad_fields.h"
#include "record_at.h"
#include "sim/pad_record.h"

namespace kamata::v1 {

inline constexpr auto kPadMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::Pad, kind, pad::kKind, State),
    KAMATA_FIELD(sim::Pad, connection, pad::kConnection, State),
    KAMATA_FIELD(sim::Pad, scheme, pad::kScheme, State),
    KAMATA_FIELD(sim::Pad, buttons, pad::kButtons, State),
    KAMATA_FIELD(sim::Pad, lastButtons, pad::kLastButtons, State),
    KAMATA_FIELD(sim::Pad, pressedButtons, pad::kPressedButtons, State),
    KAMATA_FIELD(sim::Pad, vibrationReady, pad::kVibrationReady, State),
    KAMATA_FIELD(sim::Pad, channelMode, pad::kChannelMode, State),
    KAMATA_FIELD(sim::Pad, channelFirstCount, pad::kChannelFirstCount, State),
    KAMATA_FIELD(sim::Pad, channelSecondCount, pad::kChannelSecondCount, State),
    KAMATA_FIELD(sim::Pad, channelThirdCount, pad::kChannelThirdCount, State),
    KAMATA_FIELD(sim::Pad, outputEnabled, pad::kOutputEnabled, Output),
    KAMATA_FIELD(sim::Pad, outputKind, pad::kOutputKind, Output),
    KAMATA_FIELD(sim::Pad, wheel, pad::kWheel, State),
    KAMATA_FIELD(sim::Pad, analog, pad::kAnalog, State),
    KAMATA_FIELD(sim::Pad, channelSmall, pad::kChannelSmall, State),
    KAMATA_FIELD(sim::Pad, channelPeak, pad::kChannelPeak, State),
    KAMATA_FIELD(sim::Pad, outputStrength, pad::kOutputStrength, Output),
    KAMATA_FIELD(sim::Pad, throttleSignal, pad::kThrottleSignal, State),
    KAMATA_FIELD(sim::Pad, brakeSignal, pad::kBrakeSignal, State),
});
static_assert(validMap<pad::kStride>(kPadMap, sizeof(sim::Pad), alignof(sim::Pad)));

// The pad record of player `player`, in flight: read at construction, stored by what changed on `flush()`.
using PadInFlight = RecordAt<sim::Pad, kPadMap>;

// The pad record of `player` for a stage that also holds the car at `carAddress`: the two blocks must not share a byte (simstate.md 7.5).
inline PadInFlight padOf(Call& call, std::uint32_t player, std::uint32_t carAddress) {
  if (rangesOverlap(carAddress, kCarBlockBytes, pad::recordOf(player), pad::kStride))
    call.trap("the car and the pad record overlap: a stage would see two copies of the same bytes");
  return PadInFlight(call, pad::recordOf(player));
}

}  // namespace kamata::v1
