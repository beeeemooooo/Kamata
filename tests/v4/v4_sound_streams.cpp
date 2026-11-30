// V4 for the streamed slots on the oracle's runs of r4 (docs/behaviour/streams.md 6; docs/K4_PLAN.md 3.5): what the driver's callbacks did to the three slots between two calls of the
// update tree. The oracle's tree snapshots hold the whole memory at the exit of one tick's tree and at the entry of the next; the sound trace (version 3, O3) says what happened in between: the
// mark of the tree's return, the driver's callbacks (the prepared, the refill and the finished callbacks) and the entries of the flow's calls into the music (`0x2A1118`, `0x2A13A0`, `0x2A1360`,
// `0x2A12F0`, with their arguments), in order, up to the mark of the next tree. The test makes the flow's calls on the exit state, says what the callbacks mean per slot (the pages consumed, the
// slots prepared and finished: `StreamProgress`), applies that with the port's `stepSoundStreams`, and compares the slots and what the callbacks keep beside them (the page addresses given to the
// driver, the state of the two disc reads) with the state of the next entry. Built in the V0 presets only (the state loader of the V1 tests needs the execution layer's headers).
//
//   v4_sound_streams <sound.kosn> <tree.kotr>... [--show TICK]
//
// The callbacks of the disc driver (a read is done) are not in the sound trace and are not an input of the port: its stream source does not block, so `stepSoundStreams` completes the reads
// under way before each step that reads them (D666). The order of the callbacks of different kinds inside a tick is not kept; the report is by meaning.
// Exit 0 when every transition is equal, 1 when not, 2 on an error, 77 without the files. A negative control changes one slot's position in a copy of the exit state and must be reported.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "oracle_import/oracle_sound.h"
#include "oracle_import/oracle_tree.h"
#include "sim/events.h"
#include "sim/sim_data.h"
#include "sim/sound_stream.h"
#include "sim/sound_stream_flow.h"
#include "sim/sound_stream_step.h"
#include "sim/sound_channel_stage.h"
#include "sim/state_sound_tables.h"
#include "sim_image.h"
#include "state_compare.h"

using namespace kamata;

namespace {

constexpr int kExitSkip = 77;
constexpr std::uint32_t kTreeMark = 0x2045E8;
// The flow's calls into the music that the trace records with their arguments: start (the id, the paused flag), stop, go, and which two channels of four are heard (the pair).
constexpr std::uint32_t kStartMusic = 0x2A1118, kStopMusic = 0x2A13A0, kGoMusic = 0x2A1360, kChooseMusicPair = 0x2A12F0;
constexpr std::uint32_t kFlowCodeFirst = 0x2A1118, kFlowCodeEnd = 0x2A13D0;  // the music's functions lie together: a call made from inside them is a callee of another, which the port makes itself
bool isFlowCall(const oracle_import::OracleSoundEntryArguments& entry) {
  const bool nested = entry.returnAddress >= kFlowCodeFirst && entry.returnAddress < kFlowCodeEnd;
  return !nested && (entry.function == kStartMusic || entry.function == kStopMusic || entry.function == kGoMusic || entry.function == kChooseMusicPair);
}

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

// The voice mask of a callback as the slots' mask: bit s is the slot of voice 47 - s, which is bit 23 - s of the core's mask.
std::uint32_t word(const std::vector<std::uint8_t>& ram, std::uint32_t address) {
  std::uint32_t value = 0;
  std::memcpy(&value, ram.data() + address, 4);
  return value;
}

std::uint8_t slotsOf(std::uint32_t voiceMask) {
  std::uint8_t slots = 0;
  for (std::uint32_t s = 0; s < sim::kStreamSlotCount; ++s)
    if (((voiceMask >> (23 - s)) & 1u) != 0) slots |= static_cast<std::uint8_t>(1u << s);
  return slots;
}

// A callback of the trace, as it arrived: its kind and the slots of its mask.
enum class ArrivalKind : std::uint8_t { Prepared, Refill, Finished };
struct Arrival {
  ArrivalKind kind;
  std::uint8_t slots;
};

// What the arrivals of an interval mean, per slot: the report the mixer gives the port.
sim::StreamProgress progressOf(const std::vector<Arrival>& arrivals) {
  sim::StreamProgress progress;
  for (const Arrival& arrival : arrivals)
    for (std::size_t slot = 0; slot < sim::kStreamSlotCount; ++slot) {
      if (((arrival.slots >> slot) & 1u) == 0) continue;
      if (arrival.kind == ArrivalKind::Refill) ++progress.pagesPlayed[slot];
      else if (arrival.kind == ArrivalKind::Prepared) progress.preparedMask |= static_cast<std::uint8_t>(1u << slot);
      else progress.finishedMask |= static_cast<std::uint8_t>(1u << slot);
    }
  return progress;
}

// The callbacks of the records of a tick between two places, in order, and the flow's calls into the music among them. The prepared callback is type 1 with the second word 4.
void collect(const std::vector<oracle_import::OracleSoundRecord>& records, std::size_t from, std::size_t to, std::vector<Arrival>& out, std::vector<oracle_import::OracleSoundEntryArguments>& flow,
             std::map<std::string, unsigned>& unknown) {
  for (std::size_t i = from; i < to; ++i) {
    if (const auto* entry = std::get_if<oracle_import::OracleSoundEntryArguments>(&records[i]); entry != nullptr && isFlowCall(*entry)) {
      flow.push_back(*entry);
      continue;
    }
    const auto* callback = std::get_if<oracle_import::OracleSoundCallback>(&records[i]);
    if (callback == nullptr) continue;
    const std::uint8_t slots = slotsOf(callback->a1);
    if (callback->type == 1 && callback->a2 == 4) out.push_back({ArrivalKind::Prepared, slots});
    else if (callback->type == 2) out.push_back({ArrivalKind::Refill, slots});
    else if (callback->type == 3) out.push_back({ArrivalKind::Finished, slots});
    else ++unknown["type " + std::to_string(callback->type) + " word " + std::to_string(callback->a2)];
  }
}

// The index of the tree's mark in a tick's records, -1 when there is none or more than one.
std::int64_t treeMark(const std::vector<oracle_import::OracleSoundRecord>& records) {
  std::int64_t at = -1;
  for (std::size_t i = 0; i < records.size(); ++i)
    if (const auto* mark = std::get_if<oracle_import::OracleSoundMark>(&records[i]); mark != nullptr && mark->address == kTreeMark) {
      if (at >= 0) return -1;
      at = static_cast<std::int64_t>(i);
    }
  return at;
}

// The index of the record that says the game came back from the tree in a tick's records, -1 when there is none or more than one.
std::int64_t treeReturn(const std::vector<oracle_import::OracleSoundRecord>& records) {
  std::int64_t at = -1;
  for (std::size_t i = 0; i < records.size(); ++i)
    if (const auto* returned = std::get_if<oracle_import::OracleSoundReturn>(&records[i]); returned != nullptr && returned->function == kTreeMark) {
      if (at >= 0) return -1;
      at = static_cast<std::int64_t>(i);
    }
  return at;
}

bool streamField(const std::string& where) { return where.rfind("sound stream slot", 0) == 0 || where.rfind("stream ", 0) == 0; }

struct Totals {
  unsigned transitions = 0, equal = 0, differ = 0, skipped = 0, callbacks[4] = {}, stops = 0, clips = 0, loaderNotes = 0, controlSeen = 0, controlMissed = 0, readsUnderWay = 0, flowCalls = 0;
  std::map<std::string, unsigned> fields, unknown;
  std::vector<std::uint32_t> stopTicks, differTicks;
};

}  // namespace

int main(int argc, char** argv) {
  const char* soundPath = nullptr;
  std::vector<const char*> treePaths;
  std::uint32_t showTick = 0xFFFFFFFFu;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--show") == 0 && i + 1 < argc) showTick = static_cast<std::uint32_t>(std::strtoul(argv[++i], nullptr, 10));
    else if (soundPath == nullptr) soundPath = argv[i];
    else treePaths.push_back(argv[i]);
  }
  std::vector<std::uint8_t> soundFile;
  if (soundPath == nullptr || treePaths.empty() || !readFile(soundPath, soundFile)) {
    std::printf("SKIP: no sound trace or tree snapshot named\n");
    return kExitSkip;
  }
  const auto parsed = oracle_import::parseOracleSoundTrace(soundFile);
  if (!parsed.ok()) {
    std::printf("ERROR: %s: %s\n", soundPath, parsed.error.c_str());
    return 2;
  }
  const oracle_import::OracleSoundTrace& trace = parsed.value;
  Totals totals;
  auto stepData = std::make_unique<sim::SimData>();  // the table's presence is all the step reads of it
  stepData->sound.enabled = true;

  for (const char* path : treePaths) {
    std::vector<std::uint8_t> treeFile;
    if (!readFile(path, treeFile)) {
      std::printf("SKIP: no tree snapshot at %s\n", path);
      return kExitSkip;
    }
    auto opened = oracle_import::TreeReader::open(treeFile);
    if (!opened.ok()) {
      std::printf("ERROR: %s: %s\n", path, opened.error.c_str());
      return 2;
    }
    oracle_import::TreeReader reader = std::move(opened.value);
    oracle_import::TreeRecord record;
    std::vector<std::uint8_t> exitRam, exitScratch, entryRam, entryScratch;
    std::uint32_t exitTick = 0;
    bool haveExit = false;
    while (reader.next(record)) {
      if (record.kind == oracle_import::TreeRecordKind::Exit) {
        exitRam.assign(reader.ram().begin(), reader.ram().end());
        exitScratch.assign(reader.scratchpad().begin(), reader.scratchpad().end());
        exitTick = record.tick;
        haveExit = true;
        continue;
      }
      const std::uint32_t tick = record.tick;
      if (!haveExit || tick != exitTick + 1 || tick >= trace.ticks.size()) {
        haveExit = false;
        continue;
      }
      haveExit = false;
      ++totals.transitions;
      const auto& before = trace.ticks[tick - 1].records;
      const auto& after = trace.ticks[tick].records;
      const std::int64_t beforeReturn = treeReturn(before), afterMark = treeMark(after);
      if (beforeReturn < 0 || afterMark < 0) {
        ++totals.skipped;
        continue;
      }
      // What lies between the exit of one tree call and the entry of the next is what the trace holds between the return mark of the one and the entry mark of the other (O3): the driver's
      // callbacks and the flow's calls into the music, in the order the game made them.
      std::vector<Arrival> callbacks;
      std::vector<oracle_import::OracleSoundEntryArguments> flow;
      collect(before, static_cast<std::size_t>(beforeReturn) + 1, before.size(), callbacks, flow, totals.unknown);
      collect(after, 0, static_cast<std::size_t>(afterMark), callbacks, flow, totals.unknown);

      std::vector<std::string> notes;
      std::vector<v1::FieldDifference> differences;
      std::vector<sim::SoundEvent> events;
      unsigned callbackCounts[3] = {}, flowCallsMade = 0, readsHeld = 0;
      auto port = v1::loadState({exitRam, exitScratch}, notes);
      totals.loaderNotes += static_cast<unsigned>(notes.size());
      const std::uint32_t token = port->sound.globals.channelToken;
      const auto sink = [&](const sim::SoundEvent& e) { events.push_back(e); };
      entryRam.assign(reader.ram().begin(), reader.ram().end());
      entryScratch.assign(reader.scratchpad().begin(), reader.scratchpad().end());
      std::vector<std::string> entryNotes;
      auto expected = v1::loadState({entryRam, entryScratch}, entryNotes);
      {
        // The flow's calls into the music are made as the trace has them (the entry of each with its arguments). The port's own work on a call, every field it writes, the ramps and the voices,
        // stays compared. The announcer's clip is not marked: a clip where there was silence is read from the entry as before (one in r4's windows).
        sim::SoundData flowData;
        flowData.enabled = true;
        for (std::uint32_t i = 0; i < 41; ++i) flowData.streams.push_back({static_cast<std::int32_t>(word(exitRam, 0x30C258 + 16 * i)), static_cast<std::int32_t>(word(exitRam, 0x30C258 + 16 * i + 4))});
        sim::StateSoundTables tables(port->sound, flowData);
        const auto pan = [&](std::uint32_t i) -> std::uint16_t {
          std::uint16_t value = 0;
          std::memcpy(&value, exitRam.data() + 0x310958 + 2 * i, 2);
          return value;
        };
        for (const oracle_import::OracleSoundEntryArguments& call : flow) {
          const std::int32_t first = static_cast<std::int32_t>(call.arguments[0]), second = static_cast<std::int32_t>(call.arguments[1]);
          if (call.function == kStartMusic) sim::startMusicStream(tables, flowData.streams, first, second != 0, pan, sink);
          else if (call.function == kStopMusic) sim::stopMusicStream(tables, sink);
          else if (call.function == kGoMusic) sim::runMusicStream(tables, sink);
          else if (call.function == kChooseMusicPair) sim::chooseMusicPair(tables, first, sink);
          ++flowCallsMade;
        }
        const sim::StreamState& want = expected->sound.streams;
        sim::StreamState& have = port->sound.streams;
        if (have.slots[2].base == token && want.slots[2].repeat == 0 && want.slots[2].base != token) {
          sim::restartClip(have, 2, want.slots[2].base, static_cast<std::uint32_t>(want.slots[2].length), sink);
          ++flowCallsMade;
        }
      }
      for (const Arrival& arrival : callbacks) ++callbackCounts[static_cast<unsigned>(arrival.kind)];
      {
        sim::Events stepEvents;
        sim::stepSoundStreams(*port, *stepData, progressOf(callbacks), stepEvents);
        events.insert(events.end(), stepEvents.sound.begin(), stepEvents.sound.end());
      }
      notes.clear();
      if (tick == showTick) {
        std::printf("tick %u: callbacks:", tick);
        for (const Arrival& c : callbacks) std::printf(" %u/%u", static_cast<unsigned>(c.kind), c.slots);
        std::printf("; flow calls:");
        for (const auto& call : flow) std::printf(" %x(%d, %d)", call.function, static_cast<int>(call.arguments[0]), static_cast<int>(call.arguments[1]));
        std::printf("\n");
        auto exitState = v1::loadState({exitRam, exitScratch}, notes);
        for (std::size_t i = 0; i < 3; ++i) {
          const sim::StreamSlot& x = exitState->sound.streams.slots[i];
          const sim::StreamSlot& p = port->sound.streams.slots[i];
          const sim::StreamSlot& e = expected->sound.streams.slots[i];
          std::printf("  slot %zu exit/port/entry: open %u/%u/%u disc %u/%u/%u run %u/%u/%u pos %d/%d/%d len %d/%d/%d phase %d/%d/%d plen %d/%d/%d cursor %d/%d/%d end %d/%d/%d base %x/%x/%x rh %u/%u/%u state %u/%u/%u\n", i, x.open,
                      p.open, e.open, x.disc, p.disc, e.disc, x.run, p.run, e.run, x.position, p.position, e.position, x.length, p.length, e.length, x.phase, p.phase, e.phase, x.phaseLength, p.phaseLength, e.phaseLength,
                      x.cursor, p.cursor, e.cursor, x.end, p.end, e.end, x.base, p.base, e.base, x.readHalf, p.readHalf, e.readHalf, x.state, p.state, e.state);
        }
        std::printf("  reads exit/port/entry: %d %d / %d %d / %d %d\n", exitState->sound.streams.discRead[0], exitState->sound.streams.discRead[1], port->sound.streams.discRead[0], port->sound.streams.discRead[1],
                    expected->sound.streams.discRead[0], expected->sound.streams.discRead[1]);
      }
      // The disc driver's callback (0x296EB0, in the trace with its arguments) is not an input of the port: a read the last callback asked for is done by the next entry when the entry's state says
      // so: that is read from the entry (the input the tick would be given), and the reads still under way there are counted. Everything the port decided stays compared.
      for (std::size_t half = 0; half < expected->sound.streams.discRead.size(); ++half)
        if (port->sound.streams.discRead[half] == -1) {
          if (expected->sound.streams.discRead[half] == 1) port->sound.streams.discRead[half] = 1;
          else ++readsHeld;
        }
      for (const v1::FieldDifference& d : v1::compareWholeStates(*port, *expected))
        if (streamField(d.where)) differences.push_back(d);
      for (std::size_t kind = 0; kind < 3; ++kind) totals.callbacks[kind] += callbackCounts[kind];
      totals.flowCalls += flowCallsMade;
      totals.readsUnderWay += readsHeld;
      for (const sim::SoundEvent& e : events) {
        if (std::holds_alternative<sim::StreamStop>(e)) {
          ++totals.stops;
          totals.stopTicks.push_back(tick);
        } else if (std::holds_alternative<sim::StreamClip>(e)) {
          ++totals.clips;
        }
      }
      if (differences.empty()) {
        ++totals.equal;
      } else {
        ++totals.differ;
        for (const v1::FieldDifference& d : differences) ++totals.fields[d.where];
        totals.differTicks.push_back(tick);
        if (totals.differ <= 3) {
          std::printf("tick %u: %zu stream fields differ (%zu callbacks):", tick, differences.size(), callbacks.size());
          for (std::size_t i = 0; i < differences.size() && i < 4; ++i) std::printf(" %s", differences[i].where.c_str());
          std::printf("\n");
        }
      }
      // The negative control, on the first transition with a callback: a slot's position moved by one in a copy of the expected state must be reported.
      if (totals.controlSeen + totals.controlMissed == 0 && !callbacks.empty()) {
        auto changed = v1::loadState({entryRam, entryScratch}, notes);
        changed->sound.streams.slots[0].position = static_cast<std::int16_t>(changed->sound.streams.slots[0].position + 1);
        bool seen = false;
        for (const v1::FieldDifference& d : v1::compareWholeStates(*changed, *expected)) seen = seen || streamField(d.where);
        if (seen) ++totals.controlSeen;
        else ++totals.controlMissed;
      }
    }
    if (!reader.ok()) {
      std::printf("ERROR: %s: %s\n", path, reader.error().c_str());
      return 2;
    }
  }
  std::printf("%u transitions between a tree's exit and the next entry (%u skipped: no single tree mark): %u equal, %u different; callbacks applied: prepared %u, refill %u, finished %u; %u clip events, %u stop events",
              totals.transitions, totals.skipped, totals.equal, totals.differ, totals.callbacks[0], totals.callbacks[1], totals.callbacks[2], totals.clips, totals.stops);
  for (const std::uint32_t tick : totals.stopTicks) std::printf(" (stop at tick %u)", tick);
  std::printf("; %u flow calls (the trace's entries of the music's functions, and the clip read from the entry); %u reads still under way at the next entry; %u loader notes; negative control %s\n", totals.flowCalls, totals.readsUnderWay, totals.loaderNotes, totals.controlSeen != 0 ? "seen" : "NOT SEEN");
  if (!totals.differTicks.empty()) {
    std::printf("  ticks that differ:");
    for (const std::uint32_t tick : totals.differTicks) std::printf(" %u", tick);
    std::printf("\n");
  }
  for (const auto& [where, count] : totals.fields) std::printf("  field %s: %u\n", where.c_str(), count);
  for (const auto& [what, count] : totals.unknown) std::printf("  callback not applied (%s): %u\n", what.c_str(), count);
  return (totals.differ != 0 || totals.transitions == 0 || totals.equal == 0 || totals.controlSeen == 0) ? 1 : 0;
}
