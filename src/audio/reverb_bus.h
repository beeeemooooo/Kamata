#pragma once
// The reverbs of the mixer (docs/behaviour/audio-mixer.md 8.1 and 8.2): one for each half of the voices, with its mode, its depths and the buffer of what is sent to it in a render. It
// applies `SetReverb`; the voices and the streams add into `send(half)`, and `addReturn` runs the engines over the sends and adds the wet return to the dry bus.
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "assets/sound/reverb_modes.h"
#include "audio/command.h"
#include "audio/mix_target.h"
#include "audio/reverb.h"

namespace kamata::audio {

class ReverbBus {
 public:
  enum class Setting : std::uint8_t { Applied, BadHalf, UnknownMode };

  // `modes` are the driver's reverb modes (they must outlive the bus); none (nullptr) is a mixer with no reverb to set, where every mode a command names, and every depth that is not zero, is reported as unknown.
  explicit ReverbBus(const assets::ReverbModes* modes) : modes_(modes) {}

  // Sets a half's mode, when the command has one (which empties the engine, as the driver's mode set does), and then its depths; a depth that is not zero marks the half used. A mode the
  // driver has no table for changes nothing and is reported.
  Setting configure(const SetReverb& command);

  // Marks a half as used: an engine nothing has used is not run, and one that has been used runs for good, so a tail goes on after the sends stop.
  void use(std::uint32_t half);

  // Empties the sends for a render of `frames` frames.
  void begin(std::uint32_t frames);
  // The send of a half, to add into during the render.
  StereoBus send(std::uint32_t half);
  // Adds each used half's wet return to the dry bus.
  void addReturn(std::uint32_t frames, const StereoBus& dry);

 private:
  struct Half {
    Reverb engine;
    bool used = false;
    std::vector<std::int32_t> sendLeft;
    std::vector<std::int32_t> sendRight;
  };

  const assets::ReverbModes* modes_;
  std::array<Half, kHalfCount> halves_;
};

}  // namespace kamata::audio
