// V4 for the shipped read-back (docs/K4_PLAN.md decision 9; register row D726): the simulation reads the mixer's report of the voices (`host::SoundAdapter::readBack`), whose second bit
// follows Kamata's own envelope; the other V4 checks feed the driver's replies, and `v1_free_run` feeds silent ones, so the shipped path was never put beside the oracle. This runs r4's
// replay through the host's own path (`host::stepTick` with the race's sound, no replies from the source) and compares, tick by tick, what the simulation read with the reply the
// oracle's driver gave the game's flush at the same tick (the 64 bytes at 0x1D72300 of the flush's entry state; ORACLE_SOUND.md 6.2; behaviour/fields-sound.md 15): per voice bit 0 (on) and
// bit 1 (ended). It also compares the keys the two flushes made (the oracle's batch of the next entry carries them) to say whether the voice allocation then differs.
//
//   v4_sound_readback <sound.kosn> <r4.krpl>
//
// It measures and prints; it tunes nothing. Exit 0 when the two runs align (the same number of ticks, one flush entry in each) and the run completes, 1 when they do not align, 2 on an
// error, 77 without the files or the disc. The numbers are recorded in D726 and BASELINES (the allocator depends on envelope lengths that V6's tuning changes), not asserted here.
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "host/hash_chain.h"
#include "host/options.h"
#include "host/prepared_race.h"
#include "host/race_sound.h"
#include "host/steady_clock.h"
#include "host/tick_step.h"
#include "oracle_import/oracle_sound.h"
#include "oracle_import/oracle_sound_batch.h"
#include "sim/sound_report.h"
#include "v4/sound_batch_events.h"

using namespace kamata;

namespace {

constexpr int kExitSkip = 77;
constexpr std::uint32_t kTree = 0x2045E8, kFlush = 0x294F08, kReply = 0x1D72300;
constexpr int kFirstStreamVoice = 45;

// One race tick of the oracle: the reply its flush read, and the keys the flush made (known when the next entry's batch is seen).
struct OracleTick {
  std::array<std::uint8_t, sim::kVoiceCount> reply{};
  std::uint64_t keysOn = 0, keysOff = 0;
  bool haveKeys = false;
};

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

// The race ticks of the trace in order: a tick that holds the update tree's mark and a flush entry. Returns an error text, empty when the trace has the shape this reads.
std::string oracleTicksOf(const oracle_import::OracleSoundTrace& trace, std::vector<OracleTick>& out) {
  struct Entry {
    bool race = false;
    std::size_t raceIndex = 0;
  };
  std::vector<Entry> entries;   // every flush entry, the loader's too: a batch carries the keys of the entry before the one it is sent in
  for (const oracle_import::OracleSoundTick& tick : trace.ticks) {
    bool tree = false;
    for (const oracle_import::OracleSoundRecord& record : tick.records)
      if (const auto* mark = std::get_if<oracle_import::OracleSoundMark>(&record); mark != nullptr && mark->address == kTree) tree = true;
    std::size_t flushes = 0;
    for (const oracle_import::OracleSoundRecord& record : tick.records) {
      if (const auto* entry = std::get_if<oracle_import::OracleSoundEntryState>(&record); entry != nullptr && entry->function == kFlush) {
        ++flushes;
        Entry made;
        if (tree && flushes == 1) {
          OracleTick oracleTick;
          bool found = false;
          for (const oracle_import::OracleSoundRegion& region : entry->regions) {
            if (region.address > kReply || region.address + region.bytes.size() < kReply + sim::kVoiceCount) continue;
            for (int v = 0; v < sim::kVoiceCount; ++v) oracleTick.reply[static_cast<std::size_t>(v)] = region.bytes[kReply - region.address + static_cast<std::size_t>(v)];
            found = true;
          }
          if (!found) return "a flush entry state holds no reply bytes";
          made.race = true;
          made.raceIndex = out.size();
          out.push_back(oracleTick);
        }
        entries.push_back(made);
      } else if (const auto* call = std::get_if<oracle_import::OracleSoundCall>(&record); call != nullptr && call->function == oracle_import::kSoundBatchCall) {
        if (entries.size() < 2 || !entries[entries.size() - 2].race) continue;
        const auto translated = v4::translateSoundBatchBytes(call->sent, v4::sampleKeptAsAddress);
        if (!translated.ok()) return "a batch is refused by the translator: " + translated.error;
        OracleTick& carried = out[entries[entries.size() - 2].raceIndex];
        for (const sim::SoundEvent& event : translated.value.events)
          if (const auto* key = std::get_if<sim::VoiceKey>(&event)) (key->on ? carried.keysOn : carried.keysOff) |= std::uint64_t{1} << key->voice;
        carried.haveKeys = true;
      }
    }
    if (tree && flushes != 1) return "a race tick has " + std::to_string(flushes) + " flush entries";
  }
  return {};
}

struct Kinds {
  std::uint64_t compared = 0;          // voice reports compared (ticks times the voices)
  std::uint64_t different = 0;         // reports that are not the same byte
  std::uint64_t onNotOracle = 0;       // Kamata says on, the oracle off (bit 0)
  std::uint64_t oracleNotOn = 0;       // the oracle says on, Kamata off
  std::uint64_t endedEarly = 0;        // Kamata says ended, the oracle not (bit 1)
  std::uint64_t endedLate = 0;         // the oracle says ended, Kamata not
};

unsigned long long u(std::uint64_t value) { return static_cast<unsigned long long>(value); }

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: v4_sound_readback <sound.kosn> <r4.krpl>\n");
    return 2;
  }
  std::vector<std::uint8_t> file;
  host::RaceOptions options;
  options.replay = argv[2];
  const host::SteadyClock clock;
  const std::string disc = host::discPath(options);
  if (disc.empty() || !readFile(argv[1], file) || !std::ifstream(argv[2], std::ios::binary)) {
    std::printf("SKIP: needs the trace, the replay and the disc\n");
    return kExitSkip;
  }
  const auto trace = oracle_import::parseOracleSoundTrace(file);
  if (!trace.ok()) {
    std::printf("ERROR: %s\n", trace.error.c_str());
    return 2;
  }
  std::vector<OracleTick> oracle;
  if (const std::string why = oracleTicksOf(trace.value, oracle); !why.empty()) {
    std::printf("ERROR: %s\n", why.c_str());
    return 2;
  }
  auto race = host::prepareRace(options, disc, clock);
  if (!race.ok() || !race.value.sound) {
    std::printf("ERROR: %s\n", race.ok() ? "the race has no sound" : race.error.c_str());
    return 2;
  }
  host::RaceSource& source = race.value.source;
  std::printf("ticks: replay %llu, oracle %zu race ticks\n", u(source.ticks()), oracle.size());
  if (source.ticks() != oracle.size()) {
    std::printf("FAIL: the replay and the trace do not hold the same ticks\n");
    return 1;
  }

  Kinds kinds, streams;
  std::string firstAny, firstAllocated, firstKeyDifference, firstKeyOnDifference;
  std::uint64_t keyTicksCompared = 0, keyOnTicksDiffer = 0, keyOffTicksDiffer = 0, keyOnKamata = 0, keyOnOracle = 0;
  std::map<int, std::uint64_t> byVoice;
  std::map<std::pair<int, int>, std::uint64_t> byPair;   // (Kamata's byte, the oracle's) of the reports that differ, voices 0 to 44
  host::HashChain replay;
  for (std::uint64_t tick = 0; tick < source.ticks(); ++tick) {
    const sim::SoundReport kamata = race.value.sound->report();   // what this tick's flush reads: `host::soundReadBackFor` over a source with no replies
    const OracleTick& oracleTick = oracle[tick];
    for (int v = 0; v < sim::kVoiceCount; ++v) {
      const std::uint8_t ours = kamata.voices[static_cast<std::size_t>(v)], theirs = oracleTick.reply[static_cast<std::size_t>(v)];
      Kinds& into = v >= kFirstStreamVoice ? streams : kinds;
      ++into.compared;
      if (ours == theirs) continue;
      ++into.different;
      ++byVoice[v];
      if (v < kFirstStreamVoice) ++byPair[{ours, theirs}];
      into.onNotOracle += (ours & sim::kReportOn) && !(theirs & sim::kReportOn);
      into.oracleNotOn += !(ours & sim::kReportOn) && (theirs & sim::kReportOn);
      into.endedEarly += (ours & sim::kReportKeyDisagrees) && !(theirs & sim::kReportKeyDisagrees);
      into.endedLate += !(ours & sim::kReportKeyDisagrees) && (theirs & sim::kReportKeyDisagrees);
      const std::string where = "tick " + std::to_string(tick) + " voice " + std::to_string(v) + ": Kamata " + std::to_string(ours) + ", oracle " + std::to_string(theirs);
      if (firstAny.empty()) firstAny = where;
      if (v < kFirstStreamVoice && firstAllocated.empty()) firstAllocated = where;
    }
    const host::TickResult stepped = host::stepTick(*race.value.session, source, tick, replay, std::nullopt, race.value.sound.get());
    if (stepped.kind == host::TickKind::Ended) break;   // the race ended: the trace has no more of it
    if (stepped.kind != host::TickKind::Stepped) {
      std::printf("ERROR: tick %llu: %s\n", u(tick), stepped.message.c_str());
      return 2;
    }
    if (!oracleTick.haveKeys) continue;   // the last tick's batch is not in the trace
    std::uint64_t on = 0, off = 0;
    for (const sim::SoundEvent& event : race.value.session->events().sound)
      if (const auto* key = std::get_if<sim::VoiceKey>(&event)) (key->on ? on : off) |= std::uint64_t{1} << key->voice;
    ++keyTicksCompared;
    keyOnKamata += static_cast<std::uint64_t>(std::popcount(on));
    keyOnOracle += static_cast<std::uint64_t>(std::popcount(oracleTick.keysOn));
    keyOnTicksDiffer += on != oracleTick.keysOn;
    keyOffTicksDiffer += off != oracleTick.keysOff;
    if (on != oracleTick.keysOn && firstKeyOnDifference.empty())
      firstKeyOnDifference = "tick " + std::to_string(tick) + ": keys on Kamata " + std::to_string(on) + " oracle " + std::to_string(oracleTick.keysOn);
    if ((on != oracleTick.keysOn || off != oracleTick.keysOff) && firstKeyDifference.empty())
      firstKeyDifference = "tick " + std::to_string(tick) + ": keys on Kamata " + std::to_string(on) + " oracle " + std::to_string(oracleTick.keysOn) + ", off Kamata " + std::to_string(off) + " oracle " + std::to_string(oracleTick.keysOff);
  }

  const auto print = [](const char* name, const Kinds& k) {
    std::printf("%s: %llu compared, %llu different (Kamata on, oracle off %llu; oracle on, Kamata off %llu; ended early %llu; ended late %llu)\n", name, u(k.compared), u(k.different), u(k.onNotOracle),
                u(k.oracleNotOn), u(k.endedEarly), u(k.endedLate));
  };
  print("voices 0 to 44", kinds);
  print("stream voices 45 to 47", streams);
  std::printf("first difference: %s\nfirst difference of voices 0 to 44: %s\n", firstAny.empty() ? "none" : firstAny.c_str(), firstAllocated.empty() ? "none" : firstAllocated.c_str());
  std::printf("keys: %llu ticks compared; ticks whose key-ons differ %llu, whose key-offs differ %llu; key-ons Kamata %llu, oracle %llu; first: %s\n", u(keyTicksCompared), u(keyOnTicksDiffer),
              u(keyOffTicksDiffer), u(keyOnKamata), u(keyOnOracle), firstKeyDifference.empty() ? "none" : firstKeyDifference.c_str());
  std::printf("first different key-on (the voice allocation): %s\n", firstKeyOnDifference.empty() ? "none" : firstKeyOnDifference.c_str());
  for (const auto& [pair, count] : byPair) std::printf("voices 0 to 44: Kamata %d, oracle %d in %llu reports\n", pair.first, pair.second, u(count));
  for (const auto& [voice, count] : byVoice) std::printf("voice %d differs in %llu ticks\n", voice, u(count));
  // A ratchet, not the gate's equality: the streams' report is the driver's to the tick, and the allocated voices may not differ in more reports than
  // the mixer's sample ends make today (D726; lower the bound when the ends move closer, never raise it without a register entry).
  constexpr std::uint64_t kMostAllocatedDifferences = 6319;
  if (streams.different != 0 || kinds.different > kMostAllocatedDifferences) {
    std::printf("FAIL: streams differ in %llu reports (0 allowed), voices 0 to 44 in %llu (at most %llu)\n", u(streams.different), u(kinds.different),
                u(kMostAllocatedDifferences));
    return 1;
  }
  return 0;
}
