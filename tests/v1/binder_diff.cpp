// The binders of the functions the whole races do not enter, against the original's own code (K1 gate, docs/ledger/gate-coverage.md): V0 drives the sound's stages
// through the guest tables of the thunks, but `sim::step` drives them through `StateSoundTables`, and the autopilot's binder is not the thunk's. So the paths
// the two races never take are run both ways from the states the recordings hold: the generated function on the machine (loaded with the entry image of a call),
// and the bound function over the `SimState` loaded from the same image; the two states must be equal in every field (compareWholeStates), the bits the
// original sets in the driver's request words are in the state (`SoundReverb`), which the comparison covers, and the functions the original calls outside the tree
// (the channel functions: not registered, so each lookup is counted) must be the ones the bound events name.
//
//   v1_binder_diff <tree.kotr>... [--every N] [--show K]
//   exit 0 when every case of every sampled call agrees, 1 when one differs, 2 an error, 77 no snapshot
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include "oracle_import/oracle_tree.h"
#include "sim/bound_tree.h"
#include "sim_data_load.h"
#include "sim_image.h"
#include "state_compare.h"
#include "thunks/sound_delivery.h"
#include "tree_machine.h"

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;

constexpr int kExitSkip = 77;

// One call of the original's function: its address and arguments.
struct Step {
  std::uint32_t function;
  std::vector<std::uint32_t> arguments;
};

// A case: the calls the original gets in turn on one machine, and what the bound tree does in their place.
struct Case {
  std::string name;
  std::vector<Step> steps;
  std::function<void(kamata::sim::BoundTree&)> bound;
  std::int32_t occupiedGroup = -1;  // 0 and up: the image is first changed so that all 48 voices are in use by handles of other callers, in this group (`occupyEveryVoice`)
};

// The two races never have a voice taken from another caller's handle (the voices the tree's requests find are free), so the hand-over is made to happen: every voice
// is put in use (slot 0, state 1, the allocator's state word 2, the group of the lowest priority) and owned by a handle word of its own (a block of the game's memory the handles live in),
// which holds the voice and plays it, naming it back. The same bytes go into both machines.
void occupyEveryVoice(kamata::v1::Call& call, std::int32_t group) {
  using namespace kamata::v1::sound_memory;
  for (std::int32_t v = 0; v < 48; ++v) {
    const std::uint32_t handle = 0x1D9A960u + 4u * static_cast<std::uint32_t>(v);
    call.writeU32(voiceAddress(v) + kVoiceOwner, handle);
    call.writeU32(handle, 1u | 2u | (static_cast<std::uint32_t>(v) << 2) | (static_cast<std::uint32_t>(group) << 8));
    call.writeU32(voiceAddress(v) + kVoiceSlot, 0);
    call.writeU32(voiceAddress(v) + kVoiceKey, 1);
    call.writeU32(voiceAddress(v) + kVoiceGroup, static_cast<std::uint32_t>(group));
    call.writeU32(stateWordAddress(v), 2);
  }
}

std::vector<Case> cases(const kamata::sim::SoundState& sound) {
  using kamata::sim::BoundTree;
  std::vector<Case> out;
  // 0x2A0A50: the routes of a request: a voice at once (below 0x10E and from 0x13D to the table), the queue (the others below the table start, the channel's from it),
  // the second channel function (from 0x1F4F).
  for (const std::int32_t id : {0x04, 0x20, 0x80, 0x100, 0x13D, 0x180, 0x139, 0x1F43, 0x1F44, 0x1F49, 0x1F4C, 0x1F4F, 0x1F50}) {
    char text[40];
    std::snprintf(text, sizeof text, "requestSound(0x%X)", id);
    out.push_back({text, {{0x2A0A50, {static_cast<std::uint32_t>(id), 0xFFFF, 0}}}, [id](BoundTree& tree) { tree.requestSound(id); }});
  }
  // 0x299418: the sound ramp (ramp 2 also raises the game's flag word).
  for (const auto& [ramp, frames] : {std::pair{0, 5}, std::pair{2, 10}, std::pair{3, 0}}) {
    char text[40];
    std::snprintf(text, sizeof text, "startRamp(%d, %d)", ramp, frames);
    out.push_back({text, {{0x299418, {static_cast<std::uint32_t>(ramp), static_cast<std::uint32_t>(frames)}}}, [r = ramp, f = frames](BoundTree& tree) { tree.startRamp(r, f); }});
  }
  // 0x211388: the autopilot of player 0 (the owner's race only: the demo has no player).
  out.push_back({"autopilot(0)", {{0x211388, {0}}}, [](BoundTree& tree) { tree.autopilot(0); }});
  // A burst of voice requests, one after the other on the same state: the free voices run out, so a voice is taken from another caller's handle (the hand-over, the
  // release of the voice and of its handle) and the game's own handle gives up the voice of its last sound.
  {
    const std::int32_t ids[] = {0x04, 0x20, 0x80, 0x100, 0x13D, 0x180};
    Case burst{"60 voice requests in a row", {}, [ids](BoundTree& tree) {
                 for (int i = 0; i < 60; ++i) tree.requestSound(ids[i % 6]);
               }};
    for (int i = 0; i < 60; ++i) burst.steps.push_back({0x2A0A50, {static_cast<std::uint32_t>(ids[i % 6]), 0xFFFF, 0}});
    out.push_back(std::move(burst));
    // The voices are held in the group of the lowest priority and the sounds asked for are those of the highest, so that a voice is taken: the ids below the table start
    // whose group has the largest priority byte (a voice is started at once for an id below 0x10E or from 0x13D), and the group of the smallest.
    std::int32_t lowest = 0;
    std::uint8_t lowestPriority = 255, highestPriority = 0;
    for (std::size_t g = 0; g < sound.groups.size(); ++g) {
      if (sound.groups[g].priority < lowestPriority) lowestPriority = sound.groups[g].priority, lowest = static_cast<std::int32_t>(g);
      if (sound.groups[g].priority > highestPriority) highestPriority = sound.groups[g].priority;
    }
    std::vector<std::int32_t> high;
    for (std::int32_t id = 0; id < 0x1F40 && high.size() < 6; ++id)
      if ((id < 0x10E || id >= 0x13D) && static_cast<std::size_t>(id) < sound.groups.size() && sound.groups[static_cast<std::size_t>(id)].priority == highestPriority) high.push_back(id);
    while (high.size() < 6) high.push_back(0x20);
    Case taken{"60 voice requests with every voice in use", {}, [high](BoundTree& tree) {
                 for (int i = 0; i < 60; ++i) tree.requestSound(high[static_cast<std::size_t>(i) % 6]);
               }, lowest};
    for (int i = 0; i < 60; ++i) taken.steps.push_back({0x2A0A50, {static_cast<std::uint32_t>(high[static_cast<std::size_t>(i) % 6]), 0xFFFF, 0}});
    out.push_back(std::move(taken));
  }
  return out;
}

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

// The channel functions a bound event names, in the order of the events.
std::vector<std::uint32_t> channelFunctions(const kamata::sim::Events& events) {
  using namespace kamata::v1::sound_delivery;
  std::vector<std::uint32_t> out;
  for (const kamata::sim::SoundEvent& e : events.sound) {
    if (std::holds_alternative<kamata::sim::StreamClip>(e)) out.push_back(kRestartFirst);
    else if (std::holds_alternative<kamata::sim::StreamMemoryClip>(e)) out.push_back(kRestartSecond);
    else if (std::holds_alternative<kamata::sim::StreamStop>(e)) out.push_back(kStop);
  }
  return out;
}

struct Totals {
  unsigned compared = 0, equal = 0, differ = 0, refused = 0, channelsDiffer = 0;
  std::map<std::string, unsigned> comparedBy, differBy;
  std::set<std::string> refusedBy;
};

}  // namespace

int main(int argc, char** argv) {
  std::vector<const char*> files;
  unsigned every = 100, show = 6, maxCalls = 0xFFFFFFFFu;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--every") == 0 && i + 1 < argc) every = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--show") == 0 && i + 1 < argc) show = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--ticks") == 0 && i + 1 < argc) maxCalls = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));  // the slice's flag of v1_each_file.cmake: the calls read per file
    else files.push_back(argv[i]);
  }
  if (files.empty()) {
    std::printf("usage: v1_binder_diff <tree.kotr>... [--every N] [--ticks CALLS] [--show K]\n");
    return 2;
  }
  Totals totals;
  for (const char* path : files) {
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
    kamata::v1::TreeMachine original, bound;  // the same entry image in both: the generated function runs on the first, the second only holds the image the bound side loads
    std::unique_ptr<kamata::sim::SimData> data;
    std::vector<Case> all;
    std::vector<std::string> loaderErrors;
    TreeRecord record;
    unsigned call = 0;
    while (reader.next(record)) {
      if (record.kind != TreeRecordKind::Entry) continue;
      if (call >= maxCalls) break;
      if (call++ % every != 0) continue;
      const char* why = nullptr;
      if (!original.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why) || !bound.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
        std::printf("ERROR: %s\n", why);
        return 2;
      }
      if (!data) {
        data = kamata::v1::loadData({bound.mutableRam(), bound.mutableScratchpad()}, loaderErrors);
        bound.withCall([&](kamata::v1::Call& c) { kamata::v1::loadTables(c, *data); });
      }
      all = cases(kamata::v1::loadState({bound.mutableRam(), bound.mutableScratchpad()}, loaderErrors)->sound);  // the groups of this call: the sound bank loads during a race
      for (const Case& c : all) {
        // The original's function from the entry image, on its own machine (loaded again for each case: a call changes memory).
        if (!original.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why) || !bound.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) return 2;
        if (c.name == "autopilot(0)" && kamata::v1::loadState({bound.mutableRam(), bound.mutableScratchpad()}, loaderErrors)->race.playerCount == 0) continue;  // the demo has no player
        if (c.occupiedGroup >= 0) {
          original.withCall([&](kamata::v1::Call& cc) { occupyEveryVoice(cc, c.occupiedGroup); });
          bound.withCall([&](kamata::v1::Call& cc) { occupyEveryVoice(cc, c.occupiedGroup); });
        }
        // The channel functions are not registered, so each call of one is a violation of the machine (counted, the first one's address kept): loadEntry cleared them.
        unsigned violations = 0;
        for (const Step& step : c.steps)
          violations = original.callFunction(step.function, std::initializer_list<std::uint32_t>(step.arguments.data(), step.arguments.data() + step.arguments.size()));
        const std::uint32_t firstCalled = original.violations().first_address;
        const auto expected = kamata::v1::loadState({original.mutableRam(), original.mutableScratchpad()}, loaderErrors);
        // The bound side, over the state of the same image.
        auto state = kamata::v1::loadState({bound.mutableRam(), bound.mutableScratchpad()}, loaderErrors);
        kamata::sim::Events events;
        ++totals.compared;
        ++totals.comparedBy[c.name];
        try {
          kamata::sim::BoundTree tree(*state, *data, events);
          c.bound(tree);
        } catch (const kamata::sim::SimFault& fault) {
          ++totals.refused;
          if (totals.refusedBy.insert(c.name).second && totals.refusedBy.size() <= show) std::printf("tick %u: %s: the bound function refused: %s\n", record.tick, c.name.c_str(), fault.what());
          continue;
        }
        auto differences = kamata::v1::compareWholeStates(*state, *expected);
        const std::vector<std::uint32_t> named = channelFunctions(events);
        // The original's channel functions are not run here (they are not registered): the bound side applied them to the slots, and what they do to a slot is v0_sound_streams's. Here it is
        // checked that the same ones are called.
        if (!named.empty())
          std::erase_if(differences, [](const kamata::v1::FieldDifference& d) { return d.where.rfind("sound stream slot ", 0) == 0; });
        const bool channels = violations == named.size() && (named.empty() || firstCalled == named[0]);
        totals.channelsDiffer += !channels;
        if (differences.empty() && channels) {
          ++totals.equal;
          continue;
        }
        ++totals.differ;
        ++totals.differBy[c.name];
        if (totals.differ <= show) {
          std::printf("tick %u: %s: %zu fields differ%s\n", record.tick, c.name.c_str(), differences.size(),
                      channels ? "" : ", the channel functions called differ");
          for (std::size_t i = 0; i < differences.size() && i < 6; ++i) std::printf("    %s\n", differences[i].where.c_str());
        }
      }
    }
    if (!reader.ok()) {
      std::printf("ERROR: %s: %s\n", path, reader.error().c_str());
      return 2;
    }
  }
  std::printf("%u comparisons of the bound function with the original's: %u equal, %u differ (%u with the channel functions "
              "differing), %u refused by the bound function\n",
              totals.compared, totals.equal, totals.differ, totals.channelsDiffer, totals.refused);
  for (const auto& [name, count] : totals.comparedBy) std::printf("  %s: %u compared, %u differ\n", name.c_str(), count, totals.differBy.count(name) ? totals.differBy.at(name) : 0u);
  return totals.differ == 0 && totals.refused == 0 && totals.compared > 0 ? 0 : 1;
}
