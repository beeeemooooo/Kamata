// The lockstep of the race's rules (K3 S2, docs/behaviour/rules.md 5): what the original runs between the exit of one call of the update tree and the entry of the next
// (0x215578, 0x2161F8, 0x212118 of the tick, then 0x216188 of the next) is run over the oracle's exit state of the call, and the fields it writes are compared with the
// oracle's entry state of the next call. The oracle's snapshots are taken at the tree's entry and exit only, so the rules are checked from state to state of two
// consecutive calls, not in the middle of a tick.
//
// What is compared: every `State` field of the race record (the hub and the world), the five lap fields of every car, the pad words of the data section and the
// players' pad records (`State` fields: the pad driver's, K3 S2 slice 2; the sample it is given is the entry state's host half, as the host would give it) and the
// flyover's clock (F2, D464: its counter and skip, and its end, which is the race record's `modeSeen`, `frameCounter` and the rest it changes). What the original runs in between that is
// not the rules and writes a compared field is outside: the cars' tint, which the draw pass writes, is applied from the oracle's entry (counted apart). The particles' ageing (0x2090B8, which
// runs before the tree) is ours and is compared: every field of the pool, its cursors and the first random stream (K3b B2b, D32).
//
//   v1_rules_lockstep <tree.kotr>... [--calls N] [--show K] [--random-census] [--ramps]
//   --random-census: also count the draws of stream A and of the C library's generator between two calls of the tree and the live particles at each exit (K3b B2, docs/status/k3b-effects.md 1)
//   exit 0 when every pair of calls agrees, 1 when one differs, 2 an error, 77 no snapshot
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "oracle_import/oracle_tree.h"
#include "sim/events.h"
#include "sim/pad_driver_stage.h"
#include "sim/pad_setup.h"
#include "sim/race_step.h"
#include "sim/random.h"
#include "sim_data_load.h"
#include "pad_samples.h"
#include "setup_data_load.h"
#include "sim_image.h"
#include "state_walk.h"
#include "thunks/particle_map.h"
#include "tree_machine.h"

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;
using kamata::v1::FieldClass;

constexpr int kExitSkip = 77;

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

bool lapField(const char* name) {
  for (const char* wanted : {"lap", "standing", "previousLap", "otherStanding", "finishedLaps", "pulsePlanned"})
    if (std::strcmp(name, wanted) == 0) return true;
  return false;
}

// Fields the original's other code writes between the two calls (--outside name,name: the pad driver's throttle bits), and the number of pairs a field may differ in
// (--allow field=N: a difference that is counted and named, not explained; the report says which).
std::vector<std::string> g_outside;
std::map<std::string, unsigned> g_allow;

// How many draws of the generator's recurrence lead from `from` to `to` (D32, D34: who draws between two calls of the tree), or -1 when none within `limit`.
long drawsBetween(std::uint32_t from, std::uint32_t to, long limit = 4096) {
  for (long k = 0; k <= limit; ++k, from = kamata::sim::nextRandomState(from))
    if (from == to) return k;
  return -1;
}

// What draws between the calls of the tree that the rules do not (--random-census): the effects' ageing draws stream A (`randomFirst`) before the tree, and the
// sound's voice starts and the sparks' draw time draw the C library's generator. Counted as the recurrence's distance from our state to the oracle's entry.
struct RandomCensus {
  std::map<long, unsigned> streamA, library;  // draws between -> pairs
  void add(std::map<long, unsigned>& histogram, long draws) { ++histogram[draws]; }

  // The effects' state at an entry: the particles whose life (record +0x20, 0x50-byte records from 0x335260) is above zero and the spark slots in use
  // (0x18D0-byte slots from 0x01D9CAB0, byte 0), to choose the ticks a capture of the original's draws should cover.
  struct PoolAt {
    unsigned tick, particles, sparkSlots;
  };
  std::vector<PoolAt> pool;
  // Pairs by (an ageing draw in the gap, a live particle in the pool the ageing found): a draw with no particle, or a particle that never draws, would be
  // a draw the pool does not explain.
  unsigned gapWithParticle = 0, gapWithoutParticle = 0, quietWithParticle = 0, quietWithoutParticle = 0;
  void crossTab(long draws) {
    const bool particle = !pool.empty() && pool.back().particles != 0;
    (draws != 0 ? (particle ? gapWithParticle : gapWithoutParticle) : (particle ? quietWithParticle : quietWithoutParticle))++;
  }
  void addPool(unsigned tick, std::span<const std::uint8_t> ram) {
    constexpr std::uint32_t kPool = 0x335260u, kRecord = 0x50u, kCount = 0x380u, kSparks = 0x01D9CAB0u, kSlot = 0x18D0u, kSlots = 8u;
    if (ram.size() < kSparks + kSlot * kSlots) return;
    PoolAt at{tick, 0, 0};
    for (std::uint32_t i = 0; i < kCount; ++i) {
      float life;
      std::memcpy(&life, ram.data() + kPool + kRecord * i + 0x20u, 4);
      if (life > 0.0f) ++at.particles;
    }
    for (std::uint32_t i = 0; i < kSlots; ++i)
      if (ram[kSparks + kSlot * i] != 0) ++at.sparkSlots;
    pool.push_back(at);
  }
};

struct Totals {
  unsigned pairs = 0, exact = 0, differing = 0, refused = 0, hudWords = 0, tintPairs = 0, pausedTicks = 0;
  long firstTick = -1;
  std::map<std::string, unsigned> fields;
  RandomCensus random;
};

bool g_randomCensus = false;
bool g_rampCompare = false;  // --ramps: also compare the sound ramps the flow starts (the levels the countdown's raise goes to are the loader's, not in the tree's image: use it on mode 5's fades)

// The fields of `ours` that differ from `theirs`: the race record's `State` fields, the cars' lap fields and the word 0x2144C0 hands the car (`pulsePlanned`), and the exit word.
std::vector<std::string> differences(const kamata::sim::SimState& ours, const kamata::sim::SimState& theirs) {
  std::vector<std::string> out;
  kamata::v1::walkMappedRecords(ours, theirs, theirs, [&](const auto& a, const auto& b, const auto&, const auto& map, const std::string& label, kamata::v1::Scope) {
    const bool race = label == "race";
    const bool car = label.rfind("car ", 0) == 0;
    const bool pads = label == "words" || label.rfind("pad ", 0) == 0 || label == "intro" || label == "race end";
    if (!race && !car && !pads) return;
    const auto* x = reinterpret_cast<const std::uint8_t*>(&a);
    const auto* y = reinterpret_cast<const std::uint8_t*>(&b);
    for (const kamata::v1::FieldEntry& f : map) {
      if ((race || pads) && f.kind != FieldClass::State) continue;
      if (label == "words" && std::strncmp(f.name, "pad", 3) != 0 && std::strncmp(f.name, "live", 4) != 0) continue;
      if (race && std::any_of(g_outside.begin(), g_outside.end(), [&](const std::string& o) { return std::string(f.name).rfind(o, 0) == 0; })) continue;
      if (car && !(f.kind == FieldClass::State && lapField(f.name))) continue;
      if (std::memcmp(x + f.memberOffset, y + f.memberOffset, f.bytes) != 0) {
        std::string at = label + " " + f.name;
        if (f.group != nullptr) at = label + " " + f.group + "[" + std::to_string(f.element) + "] " + f.name;
        std::uint32_t ours = 0, theirs = 0;  // the first word of the field, for the first line of each
        std::memcpy(&ours, x + f.memberOffset, f.bytes < 4 ? f.bytes : 4);
        std::memcpy(&theirs, y + f.memberOffset, f.bytes < 4 ? f.bytes : 4);
        out.push_back(at + " ours " + std::to_string(static_cast<std::int32_t>(ours)) + " theirs " + std::to_string(static_cast<std::int32_t>(theirs)));
      }
    }
  });
  return out;
}

// The sound ramps the race's flow starts (the countdown's raise, mode 5's fades, the flyover's: 0x294D40's results): their target, step and whether they run. The counter and the
// current value are the sound flush's (0x294EA8, after the tick) and are not compared; a ramp that ran out in the flush differs once (counted by its name).
std::vector<std::string> rampDifferences(const kamata::sim::SimState& ours, const kamata::sim::SimState& theirs) {
  std::vector<std::string> out;
  for (std::size_t r = 0; r < 5; ++r) {
    const auto& a = ours.sound.ramps[r];
    const auto& b = theirs.sound.ramps[r];
    const std::string name = "sound ramp " + std::to_string(r) + " ";
    if (a.target != b.target) out.push_back(name + "target ours " + std::to_string(a.target) + " theirs " + std::to_string(b.target));
    if (a.step != b.step) out.push_back(name + "step ours " + std::to_string(a.step) + " theirs " + std::to_string(b.step));
    if (a.active != b.active) out.push_back(name + "active ours " + std::to_string(a.active) + " theirs " + std::to_string(b.active));
  }
  return out;
}

// The particles' ageing (0x2090B8, run by stepRaceBeforeTree) against the oracle's pool at the next entry (K3b B2b, D32): every field of every record, the ring cursors and the
// first random stream, which the ageing draws. A field is named without its record's number (the key the totals count); the first value of each is printed.
std::vector<std::string> particleDifferences(const kamata::sim::SimState& ours, const kamata::sim::SimState& theirs) {
  std::vector<std::string> out;
  const auto word = [](const std::uint8_t* bytes, std::size_t count) {
    std::uint32_t value = 0;
    std::memcpy(&value, bytes, count < 4 ? count : 4);
    return std::to_string(value);
  };
  kamata::v1::walkParticleDifferences(ours.particles, theirs.particles, [&](const char* ring, std::size_t index, const char* field, const std::uint8_t* a, const std::uint8_t* b, std::size_t bytes) {
    out.push_back(std::string("particle ") + field + " ours " + word(a, bytes) + " theirs " + word(b, bytes) + " (" + ring + " " + std::to_string(index) + ")");
  });
  if (ours.words.randomFirst != theirs.words.randomFirst)
    out.push_back("words randomFirst ours " + std::to_string(ours.words.randomFirst) + " theirs " + std::to_string(theirs.words.randomFirst));
  return out;
}

// The tint of each car comes from outside: the draw pass between the exit of a call and the next entry lights the cars and the tick's end stores the three colour values
// into them (draw_select_step.h), and the ageing reads them (phases 0 and 1). The entry's are taken and counted apart. Returns whether any differed.
bool takeTintsFromOutside(kamata::sim::SimState& ours, const kamata::sim::SimState& entry) {
  bool differed = false;
  for (std::size_t c = 0; c < ours.cars.size(); ++c)
    for (std::size_t i = 0; i < 3; ++i) {
      differed = differed || ours.cars[c].tint[i] != entry.cars[c].tint[i];
      ours.cars[c].tint[i] = entry.cars[c].tint[i];
    }
  return differed;
}

// What the HUD driver said it put in the player's record (events.hud) against the record the oracle's RAM holds at the next entry (docs/behaviour/hud.md 2):
// the car's numbers, the place, the total and the lap rows. The revs history is the view's fold of the events and is not here. `checked` counts the words.
std::vector<std::string> hudDifferences(const kamata::sim::Events& events, std::span<const std::uint8_t> ram, unsigned& checked) {
  constexpr std::uint32_t kRecordPointers = 0x335020u;  // the players' record A (hud.md 2)
  constexpr std::uint32_t kLapRows = 0x2Cu, kTotal = 0x24u, kCountdown = 0x28u, kRevs = 0x10u, kSpeed = 0x0Cu, kPlace = 0x08u, kGear = 0x04u, kManual = 0x00u;
  std::vector<std::string> out;
  const auto word = [&](std::uint32_t at) {
    std::int32_t value = 0;
    if (at <= ram.size() && ram.size() - at >= 4) std::memcpy(&value, ram.data() + at, 4);
    return value;
  };
  const auto compare = [&](const char* what, std::uint32_t record, std::uint32_t offset, std::int32_t ours) {
    ++checked;
    if (record == 0 || record > ram.size()) {  // a record pointer that points nowhere is a difference, not a read
      out.push_back(std::string("hud ") + what + ": the record pointer is " + std::to_string(record));
      return;
    }
    const std::int32_t theirs = word(record + offset);
    if (ours != theirs) out.push_back(std::string("hud ") + what + " ours " + std::to_string(ours) + " theirs " + std::to_string(theirs));
  };
  namespace call = kamata::sim::hud_call;
  const auto recordOf = [&](std::int32_t player) { return static_cast<std::uint32_t>(word(kRecordPointers + 4u * static_cast<std::uint32_t>(player))); };
  for (const kamata::sim::HudEvent& event : events.hud) {
    if (const auto* d = std::get_if<call::Dynamics>(&event)) {
      const std::uint32_t record = recordOf(d->player);
      compare("revs", record, kRevs, d->revs);
      compare("speed", record, kSpeed, d->speed);
      compare("gear", record, kGear, d->gear);
      compare("manual", record, kManual, d->manual);
    } else if (const auto* p = std::get_if<call::Place>(&event)) {
      compare("place", recordOf(p->player), kPlace, p->place);
    } else if (const auto* s = std::get_if<call::Slot>(&event)) {
      const std::uint32_t record = recordOf(s->player);
      if (s->slot == kamata::sim::kSlotTotal) compare("total", record, kTotal, s->milliseconds);
      else if (s->slot == kamata::sim::kSlotCountdown) compare("countdown", record, kCountdown, s->milliseconds);
      else compare("lap row", record, kLapRows + 4u * static_cast<std::uint32_t>(s->slot - kamata::sim::kSlotFirstRow), s->milliseconds);
    }
  }
  return out;
}

int runFile(const char* path, unsigned maxCalls, unsigned show, Totals& totals, std::unique_ptr<kamata::sim::SimData>& data, std::unique_ptr<kamata::sim::SimState>& exitState) {
  kamata::sim::PadSetups setups{};
  std::vector<std::uint8_t> file;
  if (!readFile(path, file)) {
    std::printf("SKIP: no snapshot file at %s\n", path);
    return kExitSkip;
  }
  auto opened = TreeReader::open(file);
  if (!opened.ok()) {
    std::printf("ERROR: %s: %s\n", path, opened.error.c_str());
    return 2;
  }
  TreeReader reader = std::move(opened.value);
  kamata::v1::TreeMachine machine;
  std::vector<std::string> loaderErrors;
  kamata::sim::Events events;
  TreeRecord record;
  unsigned exitTick = 0;  // the tick of the call whose exit state `exitState` is
  while (totals.pairs < maxCalls && reader.next(record)) {
    if (record.kind == TreeRecordKind::Entry) {
      const char* why = nullptr;
      if (!machine.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
        std::printf("ERROR: %s\n", why);
        return 2;
      }
      const auto entry = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
      if (!data) {
        data = kamata::v1::loadData({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
        machine.withCall([&](kamata::v1::Call& call) {
          kamata::v1::loadTables(call, *data);
          kamata::v1::loadSetupData(call, *data);  // the zones, gates and limits of the rules
        });
      }
      machine.withCall([&](kamata::v1::Call& call) { setups = kamata::v1::setupsOf(call); });
      if (exitState) {  // the pair: the exit of the call before and this entry
        ++totals.pairs;
        events.clear();
        bool refused = false;
        const kamata::sim::SimState before = *exitState;
        if (g_randomCensus) {
          totals.random.add(totals.random.library, drawsBetween(before.libraryRandom, entry->libraryRandom));
        }
        try {
          kamata::sim::stepRaceAfterTree(*exitState, *data, events);
          // A gap of ticks between the two calls is a pause (the tree does not run in a paused tick, race-flow.md 1): the paused handler runs for each, the menu's result `None` until the
          // last tick, which is the resume (the host's choice, read from the oracle's own state: the pause word is 0 at the next entry).
          for (long paused = static_cast<long>(record.tick) - static_cast<long>(exitTick) - 1; paused > 0; --paused) {
            events.clear();
            kamata::sim::stepRace(*exitState, *data, events, paused == 1 ? kamata::sim::PauseChoice::Resume : kamata::sim::PauseChoice::None);  // the dispatch: a paused state takes the paused handler
            ++totals.pausedTicks;
          }
          kamata::sim::stepPadDriver(*exitState, data->pad, setups, kamata::v1::samplesOf(*entry));
          if (takeTintsFromOutside(*exitState, *entry)) ++totals.tintPairs;
          kamata::sim::stepRaceBeforeTree(*exitState, *data);
        } catch (const kamata::sim::SimFault& fault) {
          refused = true;
          if (++totals.refused <= show) std::printf("tick %u: the rules refused: %s\n", record.tick, fault.what());
        }
        if (!refused) {
          if (g_randomCensus) {
            const long draws = drawsBetween(exitState->words.randomFirst, entry->words.randomFirst);
            totals.random.add(totals.random.streamA, draws);
            totals.random.crossTab(draws);
          }
          std::vector<std::string> diffs = differences(*exitState, *entry);
          if (exitState->raceLeft != entry->raceLeft) diffs.push_back("race left ours " + std::to_string(exitState->raceLeft) + " theirs " + std::to_string(entry->raceLeft));  // the oracle's: the flow's handler word
          for (std::string& d : hudDifferences(events, machine.ram(), totals.hudWords)) diffs.push_back(std::move(d));
          for (std::string& d : particleDifferences(*exitState, *entry)) diffs.push_back(std::move(d));
          if (g_rampCompare)
            for (std::string& d : rampDifferences(*exitState, *entry)) diffs.push_back(std::move(d));
          if (diffs.empty()) {
            ++totals.exact;
          } else {
            ++totals.differing;
            if (totals.firstTick < 0) totals.firstTick = record.tick;
            if (std::getenv("RULES_DEBUG") != nullptr && totals.differing < 40 && exitState->pads[0].channelPeak != entry->pads[0].channelPeak)
              std::printf("  debug pad 0 tick %u: before mode %u counts %u %u %u small %u peak %u; after (ours) mode %u counts %u %u %u small %u peak %u; entry mode %u counts %u %u %u small %u peak %u ready %u\n", record.tick,
                          before.pads[0].channelMode, before.pads[0].channelFirstCount, before.pads[0].channelSecondCount, before.pads[0].channelThirdCount, before.pads[0].channelSmall, before.pads[0].channelPeak,
                          exitState->pads[0].channelMode, exitState->pads[0].channelFirstCount, exitState->pads[0].channelSecondCount, exitState->pads[0].channelThirdCount, exitState->pads[0].channelSmall, exitState->pads[0].channelPeak,
                          entry->pads[0].channelMode, entry->pads[0].channelFirstCount, entry->pads[0].channelSecondCount, entry->pads[0].channelThirdCount, entry->pads[0].channelSmall, entry->pads[0].channelPeak, entry->pads[0].vibrationReady);
            if (std::getenv("RULES_DEBUG") != nullptr && totals.differing < 40 && exitState->race.signTimers != entry->race.signTimers)
              std::printf("  debug signTimers: before %d %d %d %d %d %d, entry %d %d %d %d %d %d; car 0 lap %u previous %u standing %u other %u, clock %d\n", before.race.signTimers[0], before.race.signTimers[1], before.race.signTimers[2], before.race.signTimers[3], before.race.signTimers[4], before.race.signTimers[5], entry->race.signTimers[0], entry->race.signTimers[1], entry->race.signTimers[2], entry->race.signTimers[3], entry->race.signTimers[4], entry->race.signTimers[5], before.cars[0].lap, entry->cars[0].previousLap, before.cars[0].standing, entry->cars[0].standing, before.race.raceClock);
            if (std::getenv("RULES_DEBUG") != nullptr && totals.differing < 40)
              for (std::size_t c = 0; c < exitState->cars.size(); ++c)
                if (exitState->cars[c].standing != entry->cars[c].standing)
                  std::printf("  debug car %zu: node %u previous %u changed %u key %u lap %u standing %u gates %d %d count %zu reverse %u\n", c, exitState->cars[c].node, exitState->cars[c].previousNode, exitState->cars[c].segmentChanged, exitState->cars[c].segmentKey, exitState->cars[c].lap, exitState->cars[c].standing, data->startGrid.gates[0], data->startGrid.gates[1], data->course.nodes.size(), exitState->race.reverse);
            for (const std::string& d : diffs) {
              const std::string key = d.substr(0, d.find(" ours "));
              if (++totals.fields[key] == 1 && totals.fields.size() <= show) std::printf("tick %u: %s\n", record.tick, d.c_str());
            }
          }
        }
        exitState.reset();
      }
      continue;
    }
    std::vector<std::uint8_t> ram(reader.ram().begin(), reader.ram().end()), scratchpad(reader.scratchpad().begin(), reader.scratchpad().end());
    exitState = kamata::v1::loadState({ram, scratchpad}, loaderErrors);
    exitTick = record.tick;
    if (g_randomCensus) totals.random.addPool(record.tick, ram);  // the pool the ageing of the next tick finds
  }
  if (!reader.ok()) {
    std::printf("ERROR: %s: %s\n", path, reader.error().c_str());
    return 2;
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<const char*> files;
  unsigned maxCalls = 0xFFFFFFFFu, show = 12;
  for (int i = 1; i < argc; ++i) {
    if ((std::strcmp(argv[i], "--calls") == 0 || std::strcmp(argv[i], "--ticks") == 0) && i + 1 < argc) maxCalls = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--random-census") == 0) g_randomCensus = true;
    else if (std::strcmp(argv[i], "--ramps") == 0) g_rampCompare = true;
    else if (std::strcmp(argv[i], "--show") == 0 && i + 1 < argc) show = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--outside") == 0 && i + 1 < argc) {
      for (std::string list = argv[++i]; !list.empty();) {
        const std::size_t comma = list.find(',');
        g_outside.push_back(list.substr(0, comma));
        list = comma == std::string::npos ? "" : list.substr(comma + 1);
      }
    } else if (std::strcmp(argv[i], "--allow") == 0 && i + 1 < argc) {
      const std::string spec = argv[++i];
      const std::size_t equals = spec.rfind('=');
      if (equals != std::string::npos) g_allow[spec.substr(0, equals)] = static_cast<unsigned>(std::strtoul(spec.c_str() + equals + 1, nullptr, 10));
    } else files.push_back(argv[i]);
  }
  if (files.empty()) {
    std::printf("usage: v1_rules_lockstep <tree.kotr>... [--calls N] [--show K] [--random-census]\n");
    return 2;
  }
  Totals totals;
  std::unique_ptr<kamata::sim::SimData> data;
  std::unique_ptr<kamata::sim::SimState> exitState;
  for (const char* path : files)
    if (const int rc = runFile(path, maxCalls, show, totals, data, exitState); rc != 0) return rc;
  std::printf("%u pairs of calls: %u exact, %u differ, %u refused, %u words of the HUD's record checked, %u pairs with the cars' tint taken from the entry (the draw pass's)\n", totals.pairs, totals.exact, totals.differing, totals.refused,
              totals.hudWords, totals.tintPairs);
  if (totals.pausedTicks != 0) std::printf("%u paused ticks stepped between calls (a gap of ticks is a pause)\n", totals.pausedTicks);
  for (const auto& [field, count] : totals.fields) std::printf("  %-48s %u pairs\n", field.c_str(), count);
  if (g_randomCensus) {
    const std::pair<const char*, const std::map<long, unsigned>*> kinds[] = {
        {"stream A (randomFirst): draws from our state (after the rules) to the oracle's entry, the ageing's", &totals.random.streamA},
        {"library rand: draws from the exit of a call to the next entry (voice starts, the sparks' draw time)", &totals.random.library}};
    for (const auto& [name, histogram] : kinds) {
      std::printf("%s (-1: none within 4096):\n", name);
      for (const auto& [draws, pairs] : *histogram) std::printf("  %4ld draws: %u pairs\n", draws, pairs);
    }
  }
  if (g_randomCensus && !totals.random.pool.empty()) {
    auto pool = totals.random.pool;
    unsigned anyParticles = 0, anySparks = 0;
    for (const auto& at : pool) {
      anyParticles += at.particles != 0;
      anySparks += at.sparkSlots != 0;
    }
    std::printf("effects at the exits: %zu ticks, %u with a live particle, %u with a spark slot in use\n", pool.size(), anyParticles, anySparks);
    std::printf("ageing draws in the gap x a live particle at the exit: draws+particle %u, draws without particle %u, none with particle %u, none without %u\n", totals.random.gapWithParticle,
                totals.random.gapWithoutParticle, totals.random.quietWithParticle, totals.random.quietWithoutParticle);
    std::sort(pool.begin(), pool.end(), [](const auto& a, const auto& b) { return a.particles != b.particles ? a.particles > b.particles : a.tick < b.tick; });
    for (std::size_t i = 0; i < pool.size() && i < 8; ++i) std::printf("  most particles: tick %u: %u particles, %u spark slots\n", pool[i].tick, pool[i].particles, pool[i].sparkSlots);
    std::sort(pool.begin(), pool.end(), [](const auto& a, const auto& b) { return a.sparkSlots != b.sparkSlots ? a.sparkSlots > b.sparkSlots : a.tick < b.tick; });
    for (std::size_t i = 0; i < pool.size() && i < 8; ++i) std::printf("  most spark slots: tick %u: %u particles, %u spark slots\n", pool[i].tick, pool[i].particles, pool[i].sparkSlots);
  }
  if (totals.firstTick >= 0) std::printf("first difference at tick %ld\n", totals.firstTick);
  bool beyond = totals.refused != 0;
  for (const auto& [field, count] : totals.fields) {
    const auto allowed = g_allow.find(field);
    if (allowed == g_allow.end() || count > allowed->second) beyond = true;
  }
  return beyond ? 1 : 0;
}
