#include "host/replay_input.h"

#include <string>
#include <utility>

#include "sim/pad_sample.h"
#include "sim/pad_setup.h"

namespace kamata::host {

core::Outcome<PadDriverReplay> openPadDriverReplay(std::span<const std::uint8_t> bytes) {
  using Result = core::Outcome<PadDriverReplay>;
  auto decoded = core::decodeReplay(bytes);
  if (!decoded.ok()) return Result::failure(decoded.error);
  const core::ReplayHeader& h = decoded.value.header;
  if (h.tick_record_size != 0 && h.tick_record_size != kPauseChoiceBytes && h.tick_record_size != kPauseAndStepsBytes)
    return Result::failure("replay: a tick's own record of " + std::to_string(h.tick_record_size) + " bytes is not the pad driver's (none, " + std::to_string(kPauseChoiceBytes) + ": the pause menu's choice, or " + std::to_string(kPauseAndStepsBytes) + ": the choice and the volume steps)");
  if (h.tick_record_size == kPauseAndStepsBytes && h.version < core::kReplayVersionSteps) return Result::failure("replay: a tick record with volume steps is version 4's, the file says version " + std::to_string(h.version));
  if (h.race_start.size() == 4u * kRaceStartWordsWithSteps && h.version < core::kReplayVersionSteps) return Result::failure("replay: a start block with volume steps is version 4's, the file says version " + std::to_string(h.version));
  if (h.race_start.size() == 4u * kRaceStartWordsWithCamera && h.version < core::kReplayVersionCamera) return Result::failure("replay: a start block with camera options is version 5's, the file says version " + std::to_string(h.version));
  if (h.record_size != sim::kPadSampleBytes || h.port_count != sim::kPadCount) return Result::failure("replay: the records are not the pad driver's (" + std::to_string(h.port_count) + " ports of " + std::to_string(h.record_size) + " bytes)");
  auto start = decodeRaceStart(h.race_start);
  if (!start.ok()) return Result::failure(start.error);
  const auto setups = sim::padSetupsFromRecords(h.controls);
  if (!setups) return Result::failure("replay: the controls block is not two setup records");
  if (h.seed != start.value.seed) return Result::failure("replay: the header's seed is not the start block's");
  if (h.tick_record_size != 0) {   // the file records the choice: a byte that is none is refused here, where the file is read, with the record's number (the caller names the file)
    for (std::size_t t = 0; t < decoded.value.tickCount(); ++t) {
      if (const std::uint8_t byte = decoded.value.tickRecord(t)[0]; !sim::decodePauseInput(byte))
        return Result::failure("replay: record " + std::to_string(t) + "'s pause choice " + std::to_string(byte) + " is not one");
      if (h.tick_record_size == kPauseAndStepsBytes)
        for (std::size_t k = 1; k < kPauseAndStepsBytes; ++k)
          if (decoded.value.tickRecord(t)[k] >= 16) return Result::failure("replay: record " + std::to_string(t) + "'s volume step " + std::to_string(decoded.value.tickRecord(t)[k]) + " is beyond the 16 of the tables");
    }
  }
  PadDriverReplay out;
  out.replay = std::move(decoded.value);
  out.start = start.value;
  out.setups = *setups;
  return Result::success(std::move(out));
}

core::Outcome<sim::TickInput> tickInputOf(const PadDriverReplay& r, std::size_t t) {
  using Result = core::Outcome<sim::TickInput>;
  if (t >= r.replay.tickCount()) return Result::failure("replay: record " + std::to_string(t) + " is past the file's " + std::to_string(r.replay.tickCount()));
  sim::PadSamples pads;
  for (std::size_t p = 0; p < pads.size(); ++p) {
    const auto record = r.replay.record(t, p);
    if (!sim::decodePadSample(std::span<const std::uint8_t, sim::kPadSampleBytes>(record.data(), sim::kPadSampleBytes), pads[p]))
      return Result::failure("replay: record " + std::to_string(t) + " of player " + std::to_string(p) + " is not a pad sample");
  }
  return Result::success(tickInput(r.start, pads, t));
}

std::optional<core::LiveSoundSteps> recordedSoundSteps(const PadDriverReplay& r, std::size_t t) {
  if (r.replay.header.tick_record_size != kPauseAndStepsBytes || t >= r.replay.tickCount()) return std::nullopt;
  const auto record = r.replay.tickRecord(t);
  return core::LiveSoundSteps{record[1], record[2], record[3]};
}

std::optional<sim::PauseInput> recordedPauseChoice(const PadDriverReplay& r, std::size_t t) {
  if (r.replay.header.tick_record_size == 0 || t >= r.replay.tickCount()) return std::nullopt;
  return sim::decodePauseInput(r.replay.tickRecord(t)[0]);
}

}  // namespace kamata::host
