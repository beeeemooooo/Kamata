// The lockstep's second mode (docs/behaviour/simstate.md 8.6, plan section 8): a tick of the update tree over `SimState` against the oracle's state at the
// exit of the call. Each call of an oracle snapshot starts from its entry image, loaded into a `SimState` (sim_image.h) with its `SimData` (the specifications
// and the game's tables, sim_data_load.h); `sim::step` runs the root and every function of the tree runs its stage (nothing runs on the machine since wave 5b).
// Two comparisons (state_compare.h, by field and class, `Work` skipped): the state after the tick must equal, field for field, the state after a run
// of the whole root on a second machine (the first mode: gate, 0 differences allowed, any difference is a bug of a binder, the loader or the codec), and it
// is compared with the state loaded from the oracle's exit image (printed; the fields that differ there are the first mode's float allowance cases).
//
// The sparks (D450, D451): the simulation holds no slot, so each burst event of the tick is put into the oracle's slot table of the call's entry (`applySparkBurst`, the
// view kernels) and the table must equal the oracle's at the exit, byte for byte: the proof that the event, as the tree builds it (origin, normalised direction, the
// library generator's state before it), carries what the picture needs. Counted apart from the state's comparison; any difference fails the run.
//
// (`compareStates` leaves out the handles, the current channel and the course words of the sound, the pads and the player tables: the gate compares them.)
//
//   v1_sim_lockstep <tree.kotr> [--ticks N] [--show K]
//   exit 0 when the state after the tick equals the state after a run of the whole root on the machine, in every call; the comparison with the oracle is
//   printed; 1 otherwise, 2 an error, 77 no snapshot
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "oracle_import/oracle_tree.h"
#include "sim/step.h"
#include "sim_data_load.h"
#include "sim_image.h"
#include "spark_slots.h"
#include "state_compare.h"
#include "thunks/spark_map.h"
#include "tree_machine.h"

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;

constexpr int kExitSkip = 77;

using SparkTable = std::array<kamata::v1::SparkSlot, static_cast<std::size_t>(kamata::v1::kSparkSlotCount)>;

// The oracle's spark slots in an image.
SparkTable sparkTableOf(const kamata::v1::ImageMemory& memory, std::vector<std::string>& errors) {
  SparkTable table;
  for (std::uint32_t slot = 0; slot < table.size(); ++slot)
    table[slot] = kamata::v1::image_detail::loadRecord<kamata::v1::SparkSlot>(memory, kamata::v1::spark::slotAddress(slot), kamata::v1::kSparkSlotMap, kamata::v1::spark::kSlotStride,
                                                                               "a spark slot", errors);
  return table;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: v1_sim_lockstep <tree.kotr> [--ticks N] [--show K]\n");
    return 2;
  }
  unsigned max_calls = 0xFFFFFFFFu, show = 3;
  for (int i = 2; i + 1 < argc; ++i) {
    if (std::strcmp(argv[i], "--ticks") == 0) max_calls = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
    if (std::strcmp(argv[i], "--show") == 0) show = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
  }
  std::ifstream in(argv[1], std::ios::binary);
  if (!in) {
    std::printf("SKIP: no snapshot file at %s\n", argv[1]);
    return kExitSkip;
  }
  const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  auto opened = TreeReader::open(file);
  if (!opened.ok()) {
    std::printf("ERROR: %s\n", opened.error.c_str());
    return 2;
  }
  TreeReader reader = std::move(opened.value);
  kamata::v1::TreeMachine machine, reference;  // the second runs the whole root as the first mode does: what the tick over the state must equal
  std::unique_ptr<kamata::sim::SimState> state, whole;
  std::unique_ptr<kamata::sim::SimData> data;
  kamata::sim::Events events;
  std::map<std::string, unsigned> fields;  // the fields that differed, and in how many calls
  SparkTable sparksAtEntry;
  kamata::view::SparkConstants sparkConstants{};
  unsigned burstCalls = 0, burstEvents = 0, burstsRefused = 0, sparkTablesDiffer = 0;
  unsigned calls = 0, exact = 0, differing = 0, faults = 0, unequal_to_whole = 0;
  TreeRecord record;
  std::vector<std::string> loader_errors;
  while (calls < max_calls && reader.next(record)) {
    if (record.kind == TreeRecordKind::Entry) {
      const char* why = nullptr;
      if (!machine.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
        std::printf("ERROR: %s\n", why);
        return 2;
      }
      if (!reference.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
        std::printf("ERROR: %s\n", why);
        return 2;
      }
      reference.runTree();
      whole = kamata::v1::loadState({reference.mutableRam(), reference.mutableScratchpad()}, loader_errors);
      state = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loader_errors);
      if (!data) {  // the specifications and the tables are the same in every call of a recording: read once, from the first
        data = kamata::v1::loadData({machine.mutableRam(), machine.mutableScratchpad()}, loader_errors);
        machine.withCall([&](kamata::v1::Call& call) { kamata::v1::loadTables(call, *data); });
      }
      events.clear();
      sparksAtEntry = sparkTableOf({machine.mutableRam(), machine.mutableScratchpad()}, loader_errors);
      machine.withCall([&](kamata::v1::Call& call) { sparkConstants = kamata::v1::readSparkConstants(call); });
      try {
        kamata::sim::step(*state, *data, events);
      } catch (const kamata::sim::SimFault& fault) {
        if (++faults <= show) std::printf("a function of the tree refused: %s\n", fault.what());
      }
      continue;
    }
    ++calls;
    if (!events.sparkBursts.empty()) {
      // the burst of the original takes the first free slot of the table as the call's entry left it
      SparkTable applied = sparksAtEntry;
      const auto slotAt = [&applied](std::int32_t slot) -> kamata::v1::SparkSlot& { return applied[static_cast<std::size_t>(slot)]; };
      for (const kamata::sim::SparkBurstEvent& burst : events.sparkBursts) {
        ++burstEvents;
        if (!kamata::v1::applySparkBurst(slotAt, burst, sparkConstants)) ++burstsRefused;
      }
      ++burstCalls;
      std::vector<std::uint8_t> exitRam(reader.ram().begin(), reader.ram().end()), exitScratchpad(reader.scratchpad().begin(), reader.scratchpad().end());
      const SparkTable theirs = sparkTableOf({exitRam, exitScratchpad}, loader_errors);
      if (std::memcmp(applied.data(), theirs.data(), sizeof(SparkTable)) != 0 && ++sparkTablesDiffer <= show) std::printf("tick %u: the slots after the bursts differ from the oracle's\n", record.tick);
    }
    const bool sameCursors = whole->particles.cursors.smallRing == state->particles.cursors.smallRing && whole->particles.cursors.largeRing == state->particles.cursors.largeRing;
    if (!sameCursors && ++unequal_to_whole <= show) std::printf("tick %u: the particle ring cursors differ from the whole-root run\n", record.tick);
    const bool sameFade = std::memcmp(&whole->facts.trailLevels, &state->facts.trailLevels, sizeof(state->facts.trailLevels)) == 0;
    if (!sameFade && ++unequal_to_whole <= show) std::printf("tick %u: the trail levels differ from the whole-root run\n", record.tick);
    if (const auto apart = kamata::v1::compareStates(*whole, *state); !apart.empty()) {
      if (++unequal_to_whole <= show) std::printf("tick %u: the tick over the state differs from the whole-root run: %s\n", record.tick, apart.front().where.c_str());
    }
    std::vector<std::uint8_t> ram(reader.ram().begin(), reader.ram().end()), scratchpad(reader.scratchpad().begin(), reader.scratchpad().end());
    const auto expected = kamata::v1::loadState({ram, scratchpad}, loader_errors);
    const auto differences = kamata::v1::compareStates(*state, *expected);
    if (differences.empty()) {
      ++exact;
      continue;
    }
    ++differing;
    for (const auto& d : differences) ++fields[d.where];
    if (differing <= show) {
      std::printf("tick %u: %zu fields differ from the oracle's exit state; first: %s\n", record.tick, differences.size(), differences.front().where.c_str());
      for (std::size_t i = 1; i < differences.size() && i < 6; ++i) std::printf("    then %s\n", differences[i].where.c_str());
    }
  }
  std::printf("%u calls: %u differ from the whole-root run (must be 0); against the oracle's exit state by field: %u equal, %u differ (the first mode's float allowance, "
              "not gated here); %u refused by a function, %zu loader errors\n",
              calls, unequal_to_whole, exact, differing, faults, loader_errors.size());
  std::printf("sparks: %u calls with a burst (%u bursts, %u refused as all slots busy): the slot table after them differs from the oracle's exit in %u calls (must be 0)\n", burstCalls, burstEvents,
              burstsRefused, sparkTablesDiffer);
  if (!loader_errors.empty()) std::printf("first loader error: %s\n", loader_errors.front().c_str());
  if (!fields.empty()) {
    std::printf("fields that differed (calls):");
    std::size_t n = 0;
    for (const auto& [name, count] : fields) {
      if (n++ == 12) { std::printf(" ..."); break; }
      std::printf(" %s (%u)", name.c_str(), count);
    }
    std::printf("\n");
  }
  return unequal_to_whole == 0 && sparkTablesDiffer == 0 && faults == 0 && loader_errors.empty() ? 0 : 1;
}
