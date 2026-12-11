#pragma once
// The reverb's tick (docs/behaviour/audio-mixer.md 8.3): the console's reverb formula, published for its sound chip and followed here in integers, over a work area of 16-bit samples that a
// mode sizes. One tick takes one left and one right input sample and gives one left and one right output sample; the engine (reverb.h) runs it at half the mixer's rate between a pair of
// resamplers. The mode's 32 values come from the game's sound driver (assets/sound/reverb_modes.h) and are the console's reverb registers, in their order.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/sound/reverb_modes.h"

namespace kamata::audio {

class ReverbCore {
 public:
  // The largest work area a mode may have, in units of 8 bytes (the driver's largest, 0x3008): made once, so `setMode` and `tick` never allocate.
  static constexpr std::uint32_t kMaxUnits = 0x3008;

  ReverbCore();

  // Takes the mode's values, empties the work area, moves the buffer address to its start and sets the depth to 0 (the driver's mode set, with the clear bit, does the same). False, and nothing
  // changed, for a mode with no work area or one larger than `kMaxUnits`.
  bool setMode(const assets::ReverbMode& mode);

  // The depth of each side (the console's EVOL registers): the output is the wet value times it over 0x8000, so 0x7FFF is nearly full and a negative depth inverts.
  void setDepth(std::int16_t left, std::int16_t right) {
    depthLeft_ = left;
    depthRight_ = right;
  }

  // One tick: the inputs (the sum of the voices that send to the reverb, per side) in, the outputs (after the depth) out.
  void tick(std::int16_t inLeft, std::int16_t inRight, std::int16_t& outLeft, std::int16_t& outRight);

  // The sample `offset` samples from the buffer address (wrapped inside the work area), for the tests.
  std::int16_t peek(std::int32_t offset) const { return work_[index(offset)]; }

  // Sets that sample, for the tests that need a work area in a state no input reaches within a few ticks (the extreme values of the reflections).
  void poke(std::int32_t offset, std::int16_t value) { work_[index(offset)] = value; }

 private:
  std::uint32_t index(std::int32_t offset) const;
  std::int32_t read(std::size_t field, std::int32_t extra = 0) const { return work_[index(address(field) + extra)]; }
  void write(std::size_t field, std::int32_t value) { work_[index(address(field))] = saturate(value); }
  std::int32_t address(std::size_t field) const { return std::int32_t{static_cast<std::uint16_t>(fields_[field])} * 4; }
  std::int32_t volume(std::size_t field) const { return fields_[field]; }
  static std::int16_t saturate(std::int32_t value);
  // A product over 0x8000, in 64 bits: the reflections' sums reach past 16 bits and a 32-bit product of them would overflow.
  static std::int32_t product(std::int32_t a, std::int32_t b) { return static_cast<std::int32_t>((std::int64_t{a} * b) >> 15); }
  // [into] = (input + [from] * vWALL - [into - 1 sample]) * vIIR + [into - 1 sample]: one of the four damped reflections.
  void reflect(std::size_t into, std::size_t from, std::int32_t input);
  // The two lines of one all-pass stage at `into` with the delay `delay` and the volume `volume`; returns the stage's output.
  std::int32_t allPass(std::int32_t value, std::size_t into, std::size_t delay, std::size_t volumeField);
  // One side's wet output: the four comb taps (the address fields of the side's combs), then the side's two all-pass stages (their address fields).
  std::int32_t output(const std::array<std::size_t, 4>& combs, std::size_t apf1, std::size_t apf2);

  std::vector<std::int16_t> work_;            // made for the largest mode
  std::uint32_t samples_ = 1;                 // the part of it the mode uses
  std::uint32_t at_ = 0;                      // the buffer address, in samples
  std::array<std::int16_t, assets::kReverbFieldCount> fields_{};
  std::int32_t depthLeft_ = 0;
  std::int32_t depthRight_ = 0;
};

}  // namespace kamata::audio
