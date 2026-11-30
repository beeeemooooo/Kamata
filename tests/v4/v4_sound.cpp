// V4 for sound (docs/K4_PLAN.md 3.5): the driver's batch of a tick put beside the events the simulation's flush makes, in the neutral form of `sound_batch_events.h`.
//
//   v4_sound                        the translator against batches written out from the records of r4 (a voice's start, its levels, a key, the reverb's depth), a
//                                   negative control, and the refusal of what it does not know. Needs no data.
//   v4_sound <sound.kosn>           the translator over every batch of the oracle's trace of r4: it must not fail, and the counts of key, voice fields, reverb voices and
//                                   reverb depth must not be zero. Exit 1 on any failure, 2 on an error, 77 when there is no trace file. The comparison with the flush (the
//                                   batch against the events the port's flush makes from the memory captured at the entries before it) is `v4_sound_flush`, built in the V0 presets.
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "assets/sound/sound_envelope.h"
#include "check.h"
#include "oracle_import/oracle_sound.h"
#include "oracle_import/oracle_sound_batch.h"
#include "v4/sound_batch_events.h"

using namespace kamata;

int g_failures = 0;

namespace {

constexpr int kExitSkip = 77;

std::vector<std::uint8_t> bytesOf(const std::vector<std::uint32_t>& words) {
  std::vector<std::uint8_t> out;
  for (const std::uint32_t w : words)
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(w >> (8 * i)));
  return out;
}

// The words of tick 31 of r4's batch for the second core (observed: the start of voice 24), a later tick's levels and pitch of it, a key, the reverb depth and the reverb voices.
std::vector<std::uint32_t> observedBatch() {
  std::vector<std::uint32_t> w = {0x2, 1, 0xA, 0x2000, 0x100, 0xB, 1, 0x28};
  w.push_back(0x7240);
  for (const std::uint32_t v : {0x1u, 0x600E3u, 0x1FBEu, 0u, 0u, 0x3B440000u, 0x3D00u, 0x19990u, 0u, 0u, 0u, 0u, 0u, 0u, 0x80FF0000u, 0x5FC9u}) w.push_back(v);
  w.push_back(0x7240);
  for (const std::uint32_t v : {0x2u, 0x23u, 0x179F179Fu, 0u, 0u, 0x3C000000u, 0x4339u, 0x87D0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u}) w.push_back(v);
  for (const std::uint32_t v : {0x5u, 1u, 0x3u, 0x5u, 0u, 0x10u, 0x6418u, 0u, 0xFFFFFFFFu}) w.push_back(v);
  return w;
}

void testObservedWords() {
  const auto raw = v4::translateSoundBatchBytes(bytesOf(observedBatch()), v4::sampleKeptAsAddress);
  CHECK(raw.ok());
  if (!raw.ok()) {
    std::printf("  %s\n", raw.error.c_str());
    return;
  }
  const auto& events = raw.value.events;
  CHECK(events.size() == 8);
  const auto* depth = std::get_if<sim::ReverbDepth>(&events[0]);
  CHECK(depth && depth->half == 1 && depth->left == 0x2000 && depth->right == 0x100);
  const auto* reverb = std::get_if<sim::VoiceReverb>(&events[1]);
  CHECK(reverb && reverb->voice == 24 + 3 && reverb->on);
  const sim::VoiceFields allFields{true, true, true, true, true, true, true}, levelsAndNote{true, true, true, false, false, false, false};
  const auto* start = std::get_if<sim::VoiceChange>(&events[3]);
  CHECK(start && start->voice == 24 && start->fields == allFields && start->left == 0x1FBE && start->right == 0 && start->note == 0x3B44 && start->baseNote == 0x3D00);
  CHECK(start && start->sample == v4::sampleKeptAsAddress(0x19990) && start->envelope == assets::decodeEnvelopeWords(0x80FF, 0x5FC9));
  const auto* levels = std::get_if<sim::VoiceChange>(&events[4]);
  CHECK(levels && levels->voice == 25 && levels->fields == levelsAndNote && levels->left == 0x179F && levels->right == 0x179F && levels->note == 0x3C00);
  const auto* keyOn = std::get_if<sim::VoiceKey>(&events[5]);
  CHECK(keyOn && keyOn->voice == 24 && keyOn->on && std::get<sim::VoiceKey>(events[6]).voice == 25);
  CHECK(raw.value.counts.at("voice fields") == 2 && raw.value.counts.at("key") == 2 && raw.value.keyStatusAsks == 1 && raw.value.streamCommands == 0);
  CHECK(std::get<sim::VoiceKey>(events[7]).voice == 28 && !std::get<sim::VoiceKey>(events[7]).on && std::get<sim::VoiceReverb>(events[2]).voice == 29);

  // A sample mapped by the caller: the address is looked up, not kept.
  const core::SampleRef mappedRef{909, 4};
  const auto mapped = v4::translateSoundBatchBytes(bytesOf(observedBatch()), [&](std::uint32_t) { return mappedRef; });
  CHECK(mapped.ok() && std::get<sim::VoiceChange>(mapped.value.events[3]).sample == mappedRef);
}

void testNegativeControl() {
  const auto raw = v4::translateSoundBatchBytes(bytesOf(observedBatch()), v4::sampleKeptAsAddress);
  std::vector<sim::SoundEvent> changed = raw.value.events;
  CHECK(v4::firstDifference(raw.value.events, changed).empty());
  std::get<sim::VoiceChange>(changed[4]).left = 0x179E;  // one event changed: the comparison must see it
  CHECK(!v4::firstDifference(raw.value.events, changed).empty());
  changed = raw.value.events;
  changed.pop_back();
  CHECK(!v4::firstDifference(raw.value.events, changed).empty());
}

void testRefusals() {
  const auto unknownCommand = v4::translateSoundBatchBytes(bytesOf({0x2, 0, 0x1234, 0xFFFFFFFFu}), v4::sampleKeptAsAddress);
  CHECK(!unknownCommand.ok());
  const auto unknownField = v4::translateSoundBatchBytes(
      bytesOf({0x2, 0, 0x7240, 1, 0x10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFFFFFFFFu}), v4::sampleKeptAsAddress);  // the pitch field (0x10), which no record of a tick's batch sets
  CHECK(!unknownField.ok());
  const auto twoVoices = v4::translateSoundBatchBytes(bytesOf({0x2, 0, 0x7240, 3, 0x3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFFFFFFFFu}), v4::sampleKeptAsAddress);
  CHECK(!twoVoices.ok());
  const auto noCore = v4::translateSoundBatchBytes(bytesOf({0x5, 1, 1, 0xFFFFFFFFu}), v4::sampleKeptAsAddress);
  CHECK(!noCore.ok());
  const auto noEnd = v4::translateSoundBatchBytes(bytesOf({0x2, 0}), v4::sampleKeptAsAddress);
  CHECK(!noEnd.ok());
  const auto stream = v4::translateSoundBatchBytes(bytesOf({0x2, 1, 0x202, 4, 0xE00000, 0xFFFFFFFFu}), v4::sampleKeptAsAddress);
  CHECK(stream.ok() && stream.value.streamCommands == 1 && stream.value.events.empty());  // counted, not compared yet (Q4)
}

int runTrace(const char* path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    std::printf("SKIP: no trace at %s\n", path);
    return kExitSkip;
  }
  const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const auto trace = oracle_import::parseOracleSoundTrace(file);
  if (!trace.ok()) {
    std::printf("ERROR: %s\n", trace.error.c_str());
    return 2;
  }
  std::map<std::string, std::uint32_t> counts;
  std::uint32_t batches = 0, streams = 0, asks = 0, events = 0;
  for (const oracle_import::OracleSoundTick& tick : trace.value.ticks)
    for (const oracle_import::OracleSoundRecord& record : tick.records) {
      const auto* call = std::get_if<oracle_import::OracleSoundCall>(&record);
      if (call == nullptr || call->function != oracle_import::kSoundBatchCall) continue;
      const auto batch = v4::translateSoundBatchBytes(call->sent, v4::sampleKeptAsAddress);
      if (!batch.ok()) {
        std::printf("FAIL tick %u: %s\n", tick.counter, batch.error.c_str());
        return 1;
      }
      ++batches;
      streams += batch.value.streamCommands;
      asks += batch.value.keyStatusAsks;
      events += static_cast<std::uint32_t>(batch.value.events.size());
      for (const auto& [name, n] : batch.value.counts) counts[name] += n;
    }
  std::printf("%u batches, %u events, %u key-status asks, %u stream commands (not compared yet: Q4)\n", batches, events, asks, streams);
  for (const auto& [name, n] : counts) std::printf("  %s: %u\n", name.c_str(), n);
  for (const char* kind : {"key", "voice fields", "reverb voices", "reverb depth"})
    if (counts[kind] == 0) {
      std::printf("FAIL: no \"%s\" command in the trace: the translation would pass empty\n", kind);
      return 1;
    }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc >= 2) return runTrace(argv[1]);
  testObservedWords();
  testNegativeControl();
  testRefusals();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("v4 sound translator: all checks passed\n");
  return 0;
}
