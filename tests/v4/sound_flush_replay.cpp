#include "v4/sound_flush_replay.h"

#include <array>
#include <cstring>
#include <memory>
#include <map>
#include <set>
#include <span>
#include <utility>
#include <variant>

#include "oracle_import/oracle_sound_batch.h"
#include "sim/sim_data.h"
#include "sim/sound_flush_stage.h"
#include "sim/sound_voice_stop.h"
#include "sim/state_sound_tables.h"
#include "sim_image.h"
#include "v4/captured_image.h"
#include "v4/sound_batch_events.h"

namespace kamata::v4 {
namespace {

constexpr std::uint32_t kFlush = 0x294F08;
constexpr std::uint32_t kReply = 0x1D72300, kPanTable = 0x310958;
constexpr std::uint32_t kGp = v1::image_layout::kGlobalPointer;
constexpr std::uint32_t kDriverOff = kGp - v1::sound_memory::kDriverOff;
constexpr std::size_t kMaxNotes = 5;
// The driver's direct calls the stop-all makes (0x2965D8, ORACLE_SOUND.md 4 and 6.2): select a core (its number is the first word) and key off voices (the mask is the third word).
constexpr std::uint32_t kSelectCore = 0x0002, kKeyVoices = 0x0005;
std::uint32_t wordOf(const std::vector<std::uint8_t>& sent, std::size_t index) {
  std::uint32_t word = 0;
  if (sent.size() >= 4 * (index + 1)) std::memcpy(&word, sent.data() + 4 * index, 4);
  return word;
}

struct KindNamer {
  const char* operator()(const sim::VoiceChange&) const { return "voice fields"; }
  const char* operator()(const sim::VoiceKey&) const { return "key"; }
  const char* operator()(const sim::VoiceReverb&) const { return "reverb voices"; }
  const char* operator()(const sim::ReverbMode&) const { return "reverb mode"; }
  const char* operator()(const sim::ReverbDepth&) const { return "reverb depth"; }
  const char* operator()(const sim::MasterVolume&) const { return "master volume"; }
  const char* operator()(const sim::StreamClip&) const { return "stream clip"; }
  const char* operator()(const sim::StreamMemoryClip&) const { return "stream memory clip"; }
  const char* operator()(const sim::StreamStop&) const { return "stream stop"; }
  const char* operator()(const sim::StreamDiscStart&) const { return "disc start"; }
  const char* operator()(const sim::StreamDiscRun&) const { return "disc run"; }
  const char* operator()(const sim::StreamDiscPair&) const { return "disc pair"; }
  const char* operator()(const sim::StreamDiscStop&) const { return "disc stop"; }
};

// A batch with no command at all (not even the selection of a core).
bool isEmpty(const oracle_import::OracleSoundCall& call) {
  const auto commands = oracle_import::splitSoundBatch(call.sent);
  return commands.ok() && commands.value.empty();
}

void note(FlushReplayResult& result, std::string text) {
  if (result.notes.size() < kMaxNotes) result.notes.push_back(std::move(text));
}

// The sound memory's address of a sample as a reference: what the loader's groups say the captured groups' addresses are.
class SampleMap {
 public:
  explicit SampleMap(const sim::SoundData* real) : real_(real) {}
  bool active() const { return real_ != nullptr; }

  // Learns from the captured groups against the loader's, and puts references in place of the addresses in the captured groups and voices.
  void map(sim::SoundState& captured, FlushReplayResult& result) {
    if (real_ == nullptr) return;
    static const sim::SoundGroup kNone{};
    for (std::size_t g = 0; g < real_->groups.size() && g < captured.groups.size(); ++g) {
      const sim::SoundGroup& ours = real_->groups[g];
      if (std::memcmp(&ours, &kNone, sizeof kNone) == 0 || std::memcmp(&captured.groups[g], &kNone, sizeof kNone) == 0) continue;
      const std::uint32_t address = addressOf(captured.groups[g].sample);
      const auto [at, fresh] = byAddress_.emplace(address, ours.sample);
      if (fresh) {
        ++result.addressesMapped;
        refs_.insert(ours.sample);
      } else if (!(at->second == ours.sample)) {
        ++result.mapConflicts;
      }
    }
    for (sim::SoundGroup& group : captured.groups) group.sample = of(addressOf(group.sample));
    for (sim::SoundVoice& voice : captured.voices) voice.sample = of(addressOf(voice.sample));
  }
  core::SampleRef of(std::uint32_t address) const {
    const auto at = byAddress_.find(address);
    return at != byAddress_.end() ? at->second : sampleKeptAsAddress(address);
  }
  bool isReal(core::SampleRef ref) const { return refs_.contains(ref); }

 private:
  static std::uint32_t addressOf(core::SampleRef ref) { return std::uint32_t{ref.bank} | std::uint32_t{ref.sample} << 16; }
  const sim::SoundData* real_;
  std::map<std::uint32_t, core::SampleRef> byAddress_;
  std::set<core::SampleRef> refs_;
};

}  // namespace

FlushReplayResult replayFlushOnTrace(const oracle_import::OracleSoundTrace& trace, const sim::SoundData* real, const FlushReplayHooks* hooks) {
  FlushReplayResult result;
  SampleMap samples(real);
  CapturedImage image;
  const sim::SoundData soundData{};
  // What the flushes since the last batch made, and what they made before it. Inside the flush the game first sends the buffer the previous flush filled and then fills it again, so a
  // batch carries the flush of the entry before the one it was sent in (ORACLE_SOUND.md 6.1): the group made before the last batch is the one the next batch must equal.
  std::vector<sim::SoundEvent> pending, sent;
  std::uint32_t pendingEntries = 0, sentEntries = 0;
  bool driverOff = false;       // of the entry the next batch is sent in
  // The stop-all (0x2965D8), seen as the key-off calls of both cores whose masks are the ones the port's `silenceUnlockedVoices` gives for the state of the flush entry before them: the
  // port drops the commands that flush made (the commands' cursor is set back, 0x294C78), so the next batch is empty.
  std::unique_ptr<sim::SimState> lastState;
  std::uint32_t core = 0;
  std::array<std::uint32_t, 2> keyed{};
  bool keyedCoreZero = false;
  bool stoppedAll = false;

  const auto replayEntry = [&](const oracle_import::OracleSoundEntryState& entry, std::uint32_t tick) {
    ++result.entries;
    ++pendingEntries;
    if (!image.lay(entry)) {
      result.error = "tick " + std::to_string(tick) + ": a region of an entry state lies outside the memory";
      return;
    }
    if (hooks != nullptr && hooks->adjust) hooks->adjust(image, entry, tick);
    std::vector<std::string> loaderErrors;
    auto state = v1::loadState(image.memory(), loaderErrors);
    if (!loaderErrors.empty()) {
      ++result.loaderNotes;
      note(result, "tick " + std::to_string(tick) + ": the loader says: " + loaderErrors.front());
    }
    samples.map(state->sound, result);
    driverOff = image.word(kDriverOff) != 0;
    result.driverOffEntries += driverOff;
    sim::SoundReport report;
    lastState = nullptr;
    for (std::uint32_t v = 0; v < report.voices.size(); ++v) report.voices[v] = image.byte(kReply + v);
    const auto panOf = [&](std::uint32_t i) -> std::uint16_t { return image.half(kPanTable + 2 * i); };
    try {
      sim::StateSoundTables tables(state->sound, soundData);
      sim::flushSound(tables, report, panOf, [&](const sim::SoundEvent& event) { pending.push_back(event); });
      lastState = std::move(state);
    } catch (const sim::SimFault& fault) {
      ++result.refusedByPort;
      note(result, "tick " + std::to_string(tick) + ": the port refused: " + fault.what());
    }
  };

  const auto compareBatch = [&](const oracle_import::OracleSoundCall& call, std::uint32_t tick) {
    const auto translated = translateSoundBatchBytes(call.sent, [&samples](std::uint32_t address) { return samples.of(address); });
    ++result.batches;
    std::string why;
    if (driverOff) {
      // The flush of an entry with the driver off skips the send of the buffer the flush before it filled: the batch is empty and what the earlier flush made is dropped (observed: 62
      // such batches, all empty, and 5 of them drop events: the game turns the driver off to start a stream).
      if (!isEmpty(call)) why = "the flush had the driver off, and its batch is not empty";
      result.eventsDroppedWithDriverOff += static_cast<std::uint32_t>(sent.size());
      sent.clear();
    } else if (!translated.ok()) {
      why = "the translator refused the batch: " + translated.error;
    } else if (stoppedAll) {
      // After the stop-all the port's batch is empty and the events the flush before it made are dropped (D669, D684): the batch must hold no command.
      why = firstDifference(translated.value.events, {});
      ++result.batchesAfterStopAll;
      result.stopAllBatches.push_back("tick " + std::to_string(tick) + ": " + std::to_string(sent.size()) + " events dropped");
      result.eventsDroppedByStopAll += static_cast<std::uint32_t>(sent.size());
      sent.clear();
    } else {
      why = firstDifference(translated.value.events, sent);
      if (why.empty() && !sent.empty()) {
        ++result.batchesWithEvents;
        for (const sim::SoundEvent& event : sent) {
          ++result.events[std::visit(KindNamer{}, event)];
          if (const auto* change = std::get_if<sim::VoiceChange>(&event); change != nullptr && change->fields.sample && samples.active()) ++(samples.isReal(change->sample) ? result.sampleEventsReal : result.sampleEventsAddress);
        }
      }
    }
    if (!why.empty()) {
      ++result.differingBatches;
      for (std::size_t i = 0; i < sent.size() && i < 4; ++i) why += "; the port's event " + std::to_string(i) + ": " + describe(sent[i]);
      if (result.differences.size() < kMaxNotes)
        result.differences.push_back("tick " + std::to_string(tick) + " (the flush of " + std::to_string(sentEntries) + " entries before the one this batch was sent in): " + why);
    }
    stoppedAll = false;
    sent = std::move(pending);
    sentEntries = pendingEntries;
    pending.clear();
    pendingEntries = 0;
  };

  for (const oracle_import::OracleSoundTick& tick : trace.ticks)
    for (const oracle_import::OracleSoundRecord& record : tick.records) {
      if (!result.error.empty()) return result;
      if (const auto* entry = std::get_if<oracle_import::OracleSoundEntryState>(&record)) {
        if (hooks != nullptr && hooks->seen) hooks->seen(*entry, tick.counter);
        if (entry->function == kFlush) replayEntry(*entry, tick.counter);
      } else if (const auto* call = std::get_if<oracle_import::OracleSoundCall>(&record)) {
        if (call->function == oracle_import::kSoundBatchCall) compareBatch(*call, tick.counter);
        else if (call->function == kSelectCore) core = wordOf(call->sent, 1);
        else if (call->function == kKeyVoices && core < 2) {
          // The stop-all keys core 0 and then core 1; a key call of core 0 starts the pair, the next of core 1 ends it (a stream's start keys one voice of core 1 alone).
          if (core == 0) {
            keyed[0] = wordOf(call->sent, 2);
            keyedCoreZero = lastState != nullptr;
          } else if (keyedCoreZero) {
            keyed[1] = wordOf(call->sent, 2);
            keyedCoreZero = false;
            sim::StateSoundTables tables(lastState->sound, soundData);
            const sim::SilencedVoices expected = sim::silenceUnlockedVoices(tables);  // the state is the flush entry's, spent: nothing else reads it
            if (expected.keyOffMasks == keyed) {
              ++result.stopAlls;
              stoppedAll = true;
            } else {
              note(result, "tick " + std::to_string(tick.counter) + ": the key-offs of the pair are " + std::to_string(keyed[0]) + " and " + std::to_string(keyed[1]) + ", the port's masks " + std::to_string(expected.keyOffMasks[0]) + " and " + std::to_string(expected.keyOffMasks[1]));
            }
          }
        }
      }
    }
  result.entriesWithoutBatch = pendingEntries + sentEntries;
  return result;
}

}  // namespace kamata::v4
