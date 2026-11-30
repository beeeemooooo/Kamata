#pragma once
// The host's side of the pad, read from an oracle snapshot (K3 S2, docs/behaviour/pads.md): what the original's controller driver left in a state's pad records is
// turned back into the sample the host would have given (`sim::PadSample`) and the setup the player had chosen (`sim::PadSetup`). The lockstep and the free run give
// them to `sim::stepPadDriver`, and the replay converter writes them to the file. Test tool.
#include <cstddef>
#include <cstdint>

#include "sim/pad_driver_stage.h"
#include "sim/pad_setup.h"
#include "sim/sim_state.h"
#include "thunks/pad_controls_record.h"

namespace kamata::v1 {

// The two players' samples from the pad records of `entry`: a record the original cleared (the connection word is minus one) is a pad that is not there.
inline sim::PadSamples samplesOf(const sim::SimState& entry) {
  sim::PadSamples samples;
  for (std::size_t p = 0; p < samples.size(); ++p) {
    const sim::Pad& pad = entry.pads[p];
    samples[p].present = pad.connection != -1;
    if (!samples[p].present) continue;
    samples[p].type = static_cast<std::uint8_t>(pad.scheme);
    samples[p].buttons = pad.buttons;
    samples[p].analog = pad.analog;
  }
  return samples;
}

// The players' setups from the memory a snapshot holds.
inline sim::PadSetups setupsOf(Call& call) {
  sim::PadSetups setups{};
  for (std::uint32_t p = 0; p < setups.size(); ++p) setups[p] = readPadSetup(call, p);
  return setups;
}

}  // namespace kamata::v1
