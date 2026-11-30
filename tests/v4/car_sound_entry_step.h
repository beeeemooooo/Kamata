#pragma once
// The port's cars' sound run from one captured entry of 0x29F990 (docs/K4_PLAN.md 3.5, docs/formats/ORACLE_SOUND.md 6.6), shared by V4's comparison of the cars' sound with the oracle
// (sound_cars_replay.h) and of the chain from the cars' sound to the driver's batch (sound_chain_replay.h). The state is made by the loader V0 and V1 use, over the memory the entry
// holds and nothing else (what it does not hold reads as zero), `stepCarSoundTick` is run over it, and the state is stored back over copies of that memory filled with two different
// bytes, once as loaded and once after the step: a byte the entry held (it differs from the fill in the entry's own image) or the step changed is the port's to answer for, any
// other is a word the loader read as zero because the entry did not hold it and nothing is known of it.
#include <cstdint>
#include <memory>
#include <string>

#include "oracle_import/oracle_sound.h"
#include "sim/sim_data.h"
#include "v4/captured_image.h"

namespace kamata::v4 {

class CarsEntryStep {
 public:
  enum class Status { Stepped, OutsideMemory, Refused };
  struct Outcome {
    Status status = Status::Stepped;
    std::string loaderNote;  // the loader's first remark about the entry ("" when it had none)
    std::string refusal;     // the port's fault, for Status::Refused
    bool anyCar = false;     // a car's `active` byte is set in the entry
    bool mutated = false;    // the negative control's bit was flipped in this entry
  };

  // `real` is the sound loader's data for the race the trace holds (the engines' banks, the rows, the constants, the pan weights).
  explicit CarsEntryStep(const sim::SoundData& real);

  // `mutate` flips one bit of the first car's position when it sounds (the negative control).
  Outcome step(const oracle_import::OracleSoundEntryState& entry, bool mutate);

  // What the last step left, byte by byte (valid after Status::Stepped).
  std::uint8_t entryByte(std::uint32_t address) const { return zero_.byte(address); }
  bool covered(std::uint32_t address) const { return laidA_.byte(address) != kFillA || laidB_.byte(address) != kFillB; }
  bool changed(std::uint32_t address) const { return postA_.byte(address) != preA_.byte(address) || postB_.byte(address) != preB_.byte(address); }
  // The byte the step's state holds at `address`; `consistent` is false when the two fills disagree (the byte is not the state's to give).
  std::uint8_t portByte(std::uint32_t address, bool& consistent) const {
    consistent = postA_.byte(address) == postB_.byte(address);
    return postA_.byte(address);
  }
  std::uint8_t portByteA(std::uint32_t address) const { return postA_.byte(address); }
  std::uint8_t portByteB(std::uint32_t address) const { return postB_.byte(address); }

 private:
  static constexpr std::uint8_t kFillA = 0xA5, kFillB = 0x5A;
  CapturedImage zero_, laidA_, laidB_, preA_, preB_, postA_, postB_;
  std::unique_ptr<sim::SimData> data_;
};

}  // namespace kamata::v4
