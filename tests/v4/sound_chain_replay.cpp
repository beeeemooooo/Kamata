#include "v4/sound_chain_replay.h"

#include <set>
#include <variant>

#include "v4/car_sound_entry_step.h"
#include "v4/sound_flush_replay.h"

namespace kamata::v4 {
namespace {

constexpr std::uint32_t kCarsSound = 0x29F990, kTree = 0x2045E8;

bool inVoiceBlock(std::uint32_t address) {
  return address >= v1::sound_memory::kVoices && address < v1::sound_memory::kVoices + 48 * v1::sound_memory::kVoiceStride;
}

}  // namespace

ChainReplayResult replayChainOnTrace(const oracle_import::OracleSoundTrace& trace, const sim::SoundData& real, ChainMutation mutation) {
  ChainReplayResult result;
  // The simulation runs the cars' sound where the game calls the update tree; the other ticks are the game's own loading and menus.
  std::set<std::uint32_t> raceTicks;
  for (const oracle_import::OracleSoundTick& tick : trace.ticks)
    for (const oracle_import::OracleSoundRecord& record : tick.records)
      if (const auto* mark = std::get_if<oracle_import::OracleSoundMark>(&record); mark != nullptr && mark->address == kTree) raceTicks.insert(tick.counter);

  CarsEntryStep stepper(real);
  bool stepped = false;  // the last cars' entry was stepped, in the tick `steppedTick`
  std::uint32_t steppedTick = 0;
  bool mutatedCarPosition = false, mutatedVoiceBlock = false;

  FlushReplayHooks hooks;
  hooks.seen = [&](const oracle_import::OracleSoundEntryState& entry, std::uint32_t tick) {
    if (entry.function != kCarsSound || !result.error.empty() || !raceTicks.contains(tick)) return;
    stepped = false;
    const CarsEntryStep::Outcome outcome = stepper.step(entry, mutation == ChainMutation::CarPosition && !mutatedCarPosition);
    if (outcome.status == CarsEntryStep::Status::OutsideMemory) {
      result.error = "tick " + std::to_string(tick) + ": a region of the cars' entry state lies outside the memory";
      return;
    }
    result.carsLoaderNotes += !outcome.loaderNote.empty();
    mutatedCarPosition = mutatedCarPosition || outcome.mutated;
    if (outcome.status == CarsEntryStep::Status::Refused) {
      ++result.refusedCars;
      return;
    }
    stepped = true;
    steppedTick = tick;
  };
  hooks.adjust = [&](CapturedImage& image, const oracle_import::OracleSoundEntryState& flushEntry, std::uint32_t tick) {
    if (!stepped || steppedTick != tick) {
      ++result.plainEntries;
      return;
    }
    stepped = false;  // one flush entry follows a cars' entry; a second in the tick (a loading wait) is the game's own
    ++result.chainedEntries;
    // For the control: whether the cars' sound wrote the voice block in this tick.
    bool writesVoiceBlock = false;
    for (const oracle_import::OracleSoundRegion& region : flushEntry.regions)
      for (std::size_t i = 0; i < region.bytes.size(); ++i) {
        const std::uint32_t address = region.address + static_cast<std::uint32_t>(i);
        writesVoiceBlock = writesVoiceBlock || (inVoiceBlock(address) && stepper.changed(address));
      }
    const bool mutateNow = mutation == ChainMutation::VoiceBlockBytes && !mutatedVoiceBlock && writesVoiceBlock;
    for (const oracle_import::OracleSoundRegion& region : flushEntry.regions)
      for (std::size_t i = 0; i < region.bytes.size(); ++i) {
        const std::uint32_t address = region.address + static_cast<std::uint32_t>(i);
        if (!stepper.covered(address) && !stepper.changed(address)) continue;  // the game's byte: the cars' entry does not hold it and the step did not touch it
        bool consistent = false;
        std::uint8_t value = stepper.portByte(address, consistent);
        if (!consistent) continue;  // the two fills disagree: not the state's to give
        ++result.bytesFromPort;
        const bool voice = inVoiceBlock(address);
        if (voice) {
          ++result.voiceBlockBytesFromPort;
          result.voiceBlockBytesChanged += value != stepper.entryByte(address);
        }
        if (mutateNow && voice) value ^= 1;
        result.bytesFromPortDiffering += value != region.bytes[i];
        image.put(address, value);
      }
    if (mutateNow) {
      mutatedVoiceBlock = true;
      result.mutationApplied = true;
    }
  };
  result.flush = replayFlushOnTrace(trace, &real, &hooks);
  result.mutationApplied = result.mutationApplied || mutatedCarPosition;
  if (result.error.empty()) result.error = result.flush.error;
  return result;
}

}  // namespace kamata::v4
