#pragma once
// The pad step of a tick over the state (docs/behaviour/pads.md 4): for each of the two players, the pad record made from the host's sample, the pad word the
// car is driven by (0x20FFA8's head, with the player's setup and the tables of ranges), the live pad word and the throttle flags, and the vibration's envelope
// (0x20F5C8). It runs before the race's handler in the original and so before `stepRaceBeforeTree`. The kernels are in pad_driver.h and pad_controls.h.
#include <array>
#include <cstdint>
#include <string>

#include "sim/pad_controls.h"
#include "sim/pad_data.h"
#include "sim/pad_driver.h"
#include "sim/pad_input_stage.h"
#include "sim/pad_sample.h"
#include "sim/pad_setup.h"
#include "sim/sim_fault.h"
#include "sim/sim_state.h"

namespace kamata::sim {

namespace pad_driver_detail {

// The tables of ranges the control schemes read, over `PadData`: a row beyond a table is a refusal.
class DataTables {
 public:
  explicit DataTables(const PadData& data) : data_(data) {}
  AxisRange pressure(std::uint32_t row) const { return at(data_.pressure, row, "a pressure row"); }
  AxisRange steering(std::uint32_t row) const { return at(data_.steering, row, "a steering row"); }
  std::int32_t wheelUpper(std::uint32_t index) const { return at(data_.wheelUpper, index, "a wheel upper entry"); }
  std::int32_t wheelLower(std::uint32_t index) const { return at(data_.wheelLower, index, "a wheel lower entry"); }

 private:
  template <class Table>
  static typename Table::value_type at(const Table& table, std::uint32_t index, const char* what) {
    if (index >= table.size()) throw SimFault(std::string("pad driver: ") + what + " beyond its table");
    return table[index];
  }
  const PadData& data_;
};

}  // namespace pad_driver_detail

inline void stepPadDriver(SimState& state, const PadData& data, const PadSetups& setups, const PadSamples& samples) {
  const pad_driver_detail::DataTables tables(data);
  for (std::uint32_t player = 0; player < kPadCount; ++player) {
    Pad& pad = state.pads[player];
    if (!samples[player].present) {
      clearPad(pad);
      continue;
    }
    presentPad(pad, samples[player]);
    const PadStep step = stepPad({pad.connection, pad.kind, pad.scheme, padReadingOf(pad, false), padReadingOf(pad, true)}, setups[player], tables, state.race.padsHeld != 0,
                                 static_cast<std::int16_t>(state.race.throttleHeld[player]));
    state.words.padWord[player] = static_cast<std::uint16_t>(step.controls.word);
    state.words.padExtras[2 * player] = step.controls.extras[0];
    state.words.padExtras[2 * player + 1] = step.controls.extras[1];
    if (step.publish) state.words.livePad[player] = static_cast<std::uint16_t>(step.controls.word);
    if (step.controls.throttleSignal) pad.throttleSignal = *step.controls.throttleSignal;
    if (step.controls.brakeSignal) pad.brakeSignal = *step.controls.brakeSignal;
    state.race.throttlePressed[player] = static_cast<std::uint16_t>(step.pedal.pressed);
    state.race.throttleHeld[player] = static_cast<std::uint16_t>(step.pedal.held);
    stepPadEnvelope(pad, data, setups[player].vibrationOff == 1);
  }
}

}  // namespace kamata::sim
