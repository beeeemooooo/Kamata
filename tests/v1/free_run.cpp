// The K1 gate's free run (docs/PLAN.md section 8, K1 gate; docs/behaviour/simstate.md 9.10): `sim::step` run call after call over the recording of a whole race,
// the state it makes carried from one tick to the next. It starts from the oracle's state at the first call; before each tick the `External` fields (what outside
// code writes: the pad, the front end, the host's words, the channel record) are taken from the recording's state of that call, because they are the step's input and
// the recording is where they come from. Everything else is the step's own: from the second tick on the state is not the oracle's (plain float differs from the
// original's rules in the last bits, and those differences grow: arithmetic.md 6.7).
//
// It checks, after every tick, that no float of the state's maps holds Inf or NaN outside the lanes the oracle's own states hold them in (the known lanes, taken from
// every call of the recording: the vector registers' stale NaN lanes, arithmetic.md 3.5, 3.10); that no function of the tree refuses; and it chains the state's
// hash of every tick into one replay hash (`stateHash`, sim_state.h), the number two runs and two compilers must agree on. With `--time` it also reports the time of
// the step alone.
//
// With `--disc` the `SimData` is the loader's (src/load, from the disc KAMATA_DISC_FOLDER or KAMATA_DISC_CHD names, for the race the first call's hub words
// choose) instead of the snapshot's, its sound's entries and ranges excepted (they are not in the disc's files; K2 gate check 2, docs/K2_PLAN.md section 2):
// the replay hash must not move.
//
// With `--constancy` it also lists, for the fields the maps call External or Data, how many of their records change over the recording (constancy.h: the
// candidates for SimData, register row D18). With `--moved` it prints the replay hash of the states without those fields (moved_fields.h).
//
//   v1_free_run <tree.kotr>... [--calls N] [--time] [--show K] [--disc] [--constancy] [--levels A:B]
//   exit 0 when the run reached its end with no refusal and no Inf or NaN outside the known lanes, 1 otherwise, 2 an error, 77 no snapshot
//   prints: the ticks run, the replay hash, the first hash of the chain, the Inf and NaN found, the refusal, the time
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "core/hash.h"
#include "core/replay.h"
#include "oracle_import/oracle_tree.h"
#include "constancy.h"
#include "disc_race_data.h"
#include "listener_poses.h"
#include "thunks/car_sound_map.h"
#include "sound_load_frame.h"
#include "layout_hash.h"
#include "moved_fields.h"
#include "pad_samples.h"
#include "host/race_start.h"
#include "host/replay_input.h"
#include "read_file.h"
#include "sim/events.h"
#include "sim/race_run.h"
#include "sim/race_step.h"
#include "sim/step.h"
#include "setup_data_load.h"
#include "sim_data_load.h"
#include "sim_image.h"
#include "sourced_run.h"
#include "state_compare.h"
#include "state_walk.h"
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

// The `External` fields of `from` into `to`: what the step is given each tick.
void takeExternals(kamata::sim::SimState& to, const kamata::sim::SimState& from) {
  kamata::v1::walkMappedRecords(to, from, from, [](auto& into, const auto& source, const auto&, const auto& map, const std::string&, kamata::v1::Scope) {
    auto* out = reinterpret_cast<std::uint8_t*>(&into);
    const auto* in = reinterpret_cast<const std::uint8_t*>(&source);
    for (const kamata::v1::FieldEntry& f : map)
      if (f.kind == FieldClass::External) std::memcpy(out + f.memberOffset, in + f.memberOffset, f.bytes);
  });
  to.sound.course = from.sound.course;
}

// The lanes of the floats of the state's maps that hold Inf or NaN, as "record field lane" keys (the record's number is part of the key: a NaN in car 5 is not
// excused by one the oracle had in car 0).
template <class Visit>
void nonFiniteLanes(const kamata::sim::SimState& state, Visit&& visit) {
  kamata::v1::walkMappedRecords(state, state, state, [&](const auto& record, const auto&, const auto&, const auto& map, const std::string& label, kamata::v1::Scope) {
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(&record);
    for (const kamata::v1::FieldEntry& f : map) {
      if (f.kind == FieldClass::Work || !f.isFloat) continue;
      for (std::uint32_t lane = 0; lane * 4 < f.bytes; ++lane) {
        float value;
        std::memcpy(&value, bytes + f.memberOffset + 4 * lane, 4);
        if (!std::isfinite(value)) {
          std::string key = label + " ";
          if (f.group != nullptr) key += std::string(f.group) + "[" + std::to_string(f.element) + "] ";
          visit(key + f.name + "." + std::to_string(lane));
        }
      }
    }
  });
}

struct Run {
  std::unique_ptr<kamata::sim::SimState> state;
  std::unique_ptr<kamata::sim::SimData> data;
  kamata::sim::Events events;
  kamata::sim::PadSetups setups{};
  std::uint64_t chain = kamata::core::kFnvOffset, firstHash = 0;
  unsigned ticks = 0;
  std::set<std::string> known;                           // the lanes the oracle's own states hold non-finite
  std::map<std::string, unsigned> found, foundFirstTick;  // the lanes the free run's states hold non-finite (and the tick it first did)
  std::vector<double> stepMicroseconds;
  kamata::v1::Constancy constancy;
  std::uint64_t chainWithoutMoved = kamata::core::kFnvOffset;  // the replay hash of the states with the fields D18 moves zeroed (moved_fields.h)
  std::uint64_t chainLayout = kamata::core::kFnvOffset;  // the replay hash that does not depend on the records' layout (layout_hash.h)
  std::unique_ptr<kamata::v1::SourcedRun> sourced;       // the run made from sources only (--sourced), stepped beside the recording-fed one
  struct Divergence { unsigned ticks = 0; std::uint32_t first = 0; std::string example; };
  std::map<std::string, Divergence> diverged;             // per field (the record's number dropped): how many ticks the two runs differ in, the first, an example
  std::uint64_t chainFree = kamata::core::kFnvOffset, chainSourced = kamata::core::kFnvOffset;  // the replay hashes of the two runs without what they are not expected to share
  std::uint32_t firstChainDifference = 0;
  bool noSound = false;
  bool ownSound = false;                                   // --own-sound: the sound's tables are the sound loader's (K4 Q2), not the snapshot's
  bool chaseCamera = false;                                // the camera's mode and focal length at the first call (constant in a race: the cars' sound reads them)
  float focalLength = 0;
  std::map<std::uint32_t, std::uint32_t> traceRandoms;  // --listener-from: the C library generator at the cars' sound's entry of each window (labelled one more than the tree call it precedes)
  std::map<std::uint32_t, kamata::sim::ListenerPose> listenerPoses;  // --listener-from: the camera's stored listener of each tick, from the oracle's sound trace (the run has no camera)
  unsigned compareEvery = 1;                              // the field comparison of --sourced is made every this many ticks (it is slow: the sound's tables)
  bool watchSourced = false;
  unsigned levelsFrom = 1, levelsTo = 0;                    // --levels A:B: print the sound ramps and the stream voices' levels of the run from sources after its ticks A to B
  void printLevels() const {
    const std::uint32_t tick = sourced->ticks();
    if (tick < levelsFrom || tick > levelsTo) return;
    const kamata::sim::SoundState& sound = sourced->state().sound;
    std::printf("levels after tick %u: ramps current/target/active", tick);
    for (std::size_t r = 0; r < 4; ++r) std::printf(" %zu: %u/%u/%u", r, sound.ramps[r].current, sound.ramps[r].target, sound.ramps[r].active);
    std::printf("; stream voices left/right");
    for (std::size_t v = 45; v < 48; ++v) std::printf(" %zu: %d/%d", v, sound.voices[v].left, sound.voices[v].right);
    std::printf("\n");
  }
  std::unique_ptr<kamata::host::PadDriverReplay> replay;    // --replay: the run from sources takes its start, setups and inputs from this file
  bool watchLayout = false;
  bool watchMoved = false;
  bool watchConstancy = false;
  // The host's input of the replay's record `t` (a record the file lacks ends the tool).
  kamata::sim::TickInput replayInput(std::size_t t) const {
    auto in = kamata::host::tickInputOf(*replay, t);
    if (!in.ok()) {
      std::printf("ERROR: %s\n", in.error.c_str());
      std::exit(2);
    }
    return in.value;
  }
  bool refused = false;
  std::string refusal;
  std::uint32_t refusalTick = 0;
  // The C library's generator against the oracle's, at the start of each call (the state the oracle holds at the entry): the first tick the free run's and the run from
  // sources' states differ from it, and how many calls they differ in. The oracle's draws include the cars' sound code's (K4 Q3), which neither run makes.
  struct LibraryDiff { std::uint32_t first = 0; unsigned calls = 0; std::uint32_t ours = 0, theirs = 0; };
  LibraryDiff libraryFree, librarySourced;
  void compareLibrary(LibraryDiff& diff, std::uint32_t ours, std::uint32_t theirs, std::uint32_t tick) {
    if (ours == theirs) return;
    if (diff.calls++ == 0) diff = {tick, 1, ours, theirs};
  }
};

int runFile(const char* path, unsigned maxCalls, bool timing, kamata::v1::DiscGame* disc, Run& run) {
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
  kamata::v1::TreeMachine machine;  // only the image the loaders read
  std::vector<std::string> loaderErrors;
  TreeRecord record;
  while (!run.refused && run.ticks < maxCalls && reader.next(record)) {
    if (record.kind != TreeRecordKind::Entry) continue;
    const char* why = nullptr;
    if (!machine.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
      std::printf("ERROR: %s\n", why);
      return 2;
    }
    const auto recorded = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
    if (!run.state) {
      std::printf("the first call's C library generator state is %08x, the frame word %u\n", recorded->libraryRandom, recorded->words.frameWord);
    }
    nonFiniteLanes(*recorded, [&](const std::string& key) { run.known.insert(key); });
    if (run.watchConstancy) run.constancy.observe(*recorded, record.tick);
    if (!run.state) {  // the race's first call: the state the free run starts from, and the data (read once)
      run.state = std::make_unique<kamata::sim::SimState>(*recorded);
      run.data = kamata::v1::loadData({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
      machine.withCall([&](kamata::v1::Call& call) {
        kamata::v1::loadTables(call, *run.data);
        kamata::v1::loadSetupData(call, *run.data);  // the zones, gates and limits of the rules
        run.setups = kamata::v1::setupsOf(call);     // the players' control setups (constant in a race)
      });
      if (disc != nullptr) {  // the loader's data in place of the snapshot's
        const auto selection = kamata::v1::selectionOf(machine.ram());
        kamata::load::SoundLoadRequest sound{selection.mode, selection.courseSub, static_cast<std::int32_t>(kamata::v1::snapshotWord(machine.ram(), 0x1DC0044)), 0};
        for (std::size_t car = 0; car < sound.engineCars.size(); ++car) {  // the cars' sound records: the bytes the engines' rows are picked by
          const std::uint32_t record = kamata::v1::car_sound_memory::recordAt(static_cast<std::uint32_t>(car));
          sound.engineCars[car] = {machine.ram()[record] != 0, machine.ram()[record + 1], machine.ram()[record + 2]};
        }
        sound.difficulty = static_cast<std::int32_t>(kamata::v1::snapshotWord(machine.ram(), 0x1DBFCE8));
        sound.rangeSelector = machine.ram()[0x1E36810];
        unsigned draws = 0;
        if (!kamata::v1::findLoadFrame(recorded->libraryRandom, recorded->words.frameWord, sound.frameWord, draws)) {
          std::printf("ERROR: no frame word seeds the generator to the first call's state\n");
          return 2;
        }
        auto made = disc->raceData(selection, *run.data, run.ownSound ? &sound : nullptr);
        if (!made.ok()) {
          std::printf("ERROR: the loader: %s\n", made.error.c_str());
          return 2;
        }
        run.data = std::move(made.value);
      }
      run.chaseCamera = kamata::v1::snapshotWord(machine.ram(), 0x1DC0B14) == 1;
      run.focalLength = std::bit_cast<float>(kamata::v1::snapshotWord(machine.ram(), 0x1DE0CB0));
      if (run.watchSourced) {
        kamata::sim::RaceConfig config;
        machine.withCall([&](kamata::v1::Call& call) { config = kamata::v1::loadRaceConfig(call); });
        // With the loader's tables the generator starts where the loader's draws left it (`SoundData::libraryAfterLoad`) and the cars' sound makes the draws the original makes before its first
        // tree call; without them, from the recording's own first state.
        config.libraryRandom = run.ownSound && run.data->sound.libraryAfterLoad != 0 ? run.data->sound.libraryAfterLoad : recorded->libraryRandom;
        kamata::sim::TickInput first;
        first.pads = kamata::v1::samplesOf(*recorded);
        first.frameWord = recorded->words.frameWord - 1;
        kamata::sim::CarSoundInput firstListener = kamata::v1::carSoundInputFrom(*recorded, run.chaseCamera, run.focalLength);
        if (const auto pose = run.listenerPoses.find(record.tick + 1); pose != run.listenerPoses.end()) firstListener.listener = pose->second;
        std::uint16_t seed = static_cast<std::uint16_t>(recorded->words.savedSeed);
        kamata::sim::PadSetups setups = run.setups;
        if (run.replay) {  // everything the host gives comes from the file; the data and the reference stay the recording's, and the file's selection must be the same
          if (kamata::host::encodeRaceStart({kamata::v1::selectionOf(machine.ram()), {}, 0, 0, 0}) != kamata::host::encodeRaceStart({run.replay->start.selection, {}, 0, 0, 0})) {
            std::printf("ERROR: the replay's selection is not the recording's\n");
            return 2;
          }
          config = run.replay->start.config;
          // The file's generator is the state before the cars' sound's ten start draws (D722). A run with no sound tables of its own makes none, and the recording-fed run it is compared with has the recording's state.
          if (!run.ownSound) config.libraryRandom = recorded->libraryRandom;
          seed = run.replay->start.seed;
          setups = run.replay->setups;
          first = run.replayInput(0);
        }
        run.sourced = std::make_unique<kamata::v1::SourcedRun>();
        run.sourced->start(*run.data, config, seed, setups, first, firstListener, *recorded, run.noSound);
        run.printLevels();
      }
    } else {
      takeExternals(*run.state, *recorded);
    }
    // The pads are the host's sample, read back from the recording. The end of the flyover is the simulation's: its clock counts it from the pads and the camera path's length.
    kamata::sim::TickInput input;
    input.pads = kamata::v1::samplesOf(*recorded);
    input.frameWord = recorded->words.frameWord;
    kamata::sim::CarSoundInput listener = kamata::v1::carSoundInputFrom(*recorded, run.chaseCamera, run.focalLength);  // the listener the camera stored a tick before, as the recording has it
    if (const auto pose = run.listenerPoses.find(record.tick + 1); pose != run.listenerPoses.end()) listener.listener = pose->second;
    run.events.clear();
    const auto before = std::chrono::steady_clock::now();
    try {
      if (run.ticks == 0) {  // the first call is the recording's entry: the pad step and the handler's start of the tick are already in it
        kamata::sim::step(*run.state, *run.data, run.events);
        kamata::sim::stepRaceAfterTree(*run.state, *run.data, run.events);
      } else {
        kamata::sim::stepRaceTick(*run.state, *run.data, run.setups, input, listener, run.events);
      }
    } catch (const kamata::sim::SimFault& fault) {
      run.refused = true;
      run.refusal = fault.what();
      run.refusalTick = record.tick;
      break;
    }
    const auto after = std::chrono::steady_clock::now();
    if (run.sourced) {
      try {
        run.sourced->step(run.replay ? run.replayInput(run.ticks + 1) : input, listener, *recorded);
        run.printLevels();
      } catch (const kamata::sim::SimFault& fault) {
        run.refused = true;
        run.refusal = std::string("the run from sources: ") + fault.what();
        run.refusalTick = record.tick;
        break;
      }
      {
        const std::uint64_t free = kamata::v1::layoutIndependentHash(*run.state, kamata::v1::sourcedSkips), from = kamata::v1::layoutIndependentHash(run.sourced->state(), kamata::v1::sourcedSkips);
        const std::uint64_t freeEvents = kamata::v1::eventsHashWithoutSound(run.events), fromEvents = kamata::v1::eventsHashWithoutSound(run.sourced->events());
        run.chainFree = kamata::core::fnv1a64(&freeEvents, sizeof freeEvents, kamata::core::fnv1a64(&free, sizeof free, run.chainFree));
        run.chainSourced = kamata::core::fnv1a64(&fromEvents, sizeof fromEvents, kamata::core::fnv1a64(&from, sizeof from, run.chainSourced));
        if ((free != from || freeEvents != fromEvents) && run.firstChainDifference == 0) {
          run.firstChainDifference = record.tick;
          std::printf("the two runs first differ (beyond the skipped fields) at tick %u (%s)\n", record.tick, free != from ? "the state" : "the particles");
        }
      }
      if (run.ticks % run.compareEvery == 0)
      for (const kamata::v1::FieldDifference& d : kamata::v1::compareWholeStates(run.sourced->state(), *run.state)) {
        std::string key;  // the record's number dropped, so that fourteen cars are one line
        for (std::size_t at = 0; at < d.where.size();) {
          const std::size_t end = d.where.find(' ', at);
          const std::string word = d.where.substr(at, end == std::string::npos ? std::string::npos : end - at);
          if (word.find_first_not_of("0123456789") != std::string::npos) key += (key.empty() ? "" : " ") + word;
          at = end == std::string::npos ? d.where.size() : end + 1;
        }
        Run::Divergence& v = run.diverged[key];
        if (v.ticks++ == 0) {
          v.first = record.tick;
          v.example = d.where;
        }
      }
    }
    // The generator after the tick against the oracle's at the tree's entry of the same tick: both include the cars' sound of the tick (the first call is the recording's own entry).
    // With the sound trace (--listener-from) the reference is the generator the cars' sound found at its entry two labels on (the window labelled `tick + 1` is the one before the tree of `tick`), which includes the tree's own draws of this tick.
    if (run.ticks > 0) {
      const auto next = run.traceRandoms.find(record.tick + 2);
      const std::uint32_t reference = next != run.traceRandoms.end() ? next->second : recorded->libraryRandom;
      run.compareLibrary(run.libraryFree, run.state->libraryRandom, reference, record.tick);
      if (run.sourced) run.compareLibrary(run.librarySourced, run.sourced->state().libraryRandom, reference, record.tick);
    }
    if (timing) run.stepMicroseconds.push_back(std::chrono::duration<double, std::micro>(after - before).count());
    ++run.ticks;
    const std::uint64_t tickHash = kamata::sim::stateHash(*run.state), eventsHash = kamata::sim::eventsHash(run.events);
    if (run.ticks == 1) run.firstHash = tickHash;
    run.chain = kamata::core::fnv1a64(&eventsHash, sizeof eventsHash, kamata::core::fnv1a64(&tickHash, sizeof tickHash, run.chain));
    if (run.watchLayout) {
      const std::uint64_t h = kamata::v1::layoutIndependentHash(*run.state, [](std::string_view label, std::string_view field) { return label == "race" && field.rfind("hudHold", 0) == 0; });
      run.chainLayout = kamata::core::fnv1a64(&eventsHash, sizeof eventsHash, kamata::core::fnv1a64(&h, sizeof h, run.chainLayout));
    }
    if (run.watchMoved) {
      const std::uint64_t h = kamata::v1::stateHashWithout(*run.state);
      run.chainWithoutMoved = kamata::core::fnv1a64(&h, sizeof h, run.chainWithoutMoved);
    }
    nonFiniteLanes(*run.state, [&](const std::string& key) {
      if (++run.found[key] == 1) run.foundFirstTick[key] = record.tick;
    });
  }
  if (!reader.ok()) {
    std::printf("ERROR: %s: %s\n", path, reader.error().c_str());
    return 2;
  }
  if (!loaderErrors.empty()) std::printf("first loader error in %s: %s\n", path, loaderErrors.front().c_str());
  std::printf("%s: %u ticks so far\n", path, run.ticks);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<const char*> files;
  unsigned maxCalls = 0xFFFFFFFFu, show = 8;
  bool timing = false, fromDisc = false, constancy = false, moved = false, layout = false, sourced = false, noSound = false, ownSound = false;
  unsigned compareEvery = 1;
  const char* replayPath = nullptr;
  unsigned levelsFrom = 1, levelsTo = 0;
  const char* listenerPath = nullptr;
  for (int i = 1; i < argc; ++i) {
    if ((std::strcmp(argv[i], "--calls") == 0 || std::strcmp(argv[i], "--ticks") == 0) && i + 1 < argc) maxCalls = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--show") == 0 && i + 1 < argc) show = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--time") == 0) timing = true;
    else if (std::strcmp(argv[i], "--disc") == 0) fromDisc = true;
    else if (std::strcmp(argv[i], "--constancy") == 0) constancy = true;
    else if (std::strcmp(argv[i], "--moved") == 0) moved = true;
    else if (std::strcmp(argv[i], "--layout-hash") == 0) layout = true;
    else if (std::strcmp(argv[i], "--sourced") == 0) sourced = true;
    else if (std::strcmp(argv[i], "--no-sound") == 0) noSound = true;
    else if (std::strcmp(argv[i], "--own-sound") == 0) ownSound = true;
    else if (std::strcmp(argv[i], "--replay") == 0 && i + 1 < argc) replayPath = argv[++i];
    else if (std::strcmp(argv[i], "--levels") == 0 && i + 1 < argc) std::sscanf(argv[++i], "%u:%u", &levelsFrom, &levelsTo);
    else if (std::strcmp(argv[i], "--listener-from") == 0 && i + 1 < argc) listenerPath = argv[++i];
    else if (std::strcmp(argv[i], "--compare-every") == 0 && i + 1 < argc) compareEvery = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else files.push_back(argv[i]);
  }
  if (files.empty()) {
    std::printf("usage: v1_free_run <tree.kotr>... [--calls N] [--time] [--show K] [--disc] [--constancy]\n");
    return 2;
  }
  std::unique_ptr<kamata::v1::DiscGame> disc;
  if (fromDisc) {
    const std::string where = kamata::v1::discFromEnvironment();
    if (where.empty()) {
      std::printf("SKIP: --disc needs KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
      return kExitSkip;
    }
    auto opened = kamata::v1::DiscGame::open(where);
    if (!opened.ok()) {
      std::printf("ERROR: %s\n", opened.error.c_str());
      return 2;
    }
    disc = std::move(opened.value);
    std::printf("SimData from the loader (disc %s)\n", where.c_str());
  }
  Run run;
  run.watchConstancy = constancy;
  run.watchMoved = moved;
  run.watchLayout = layout;
  run.watchSourced = sourced;
  run.noSound = noSound;
  run.ownSound = ownSound;
  run.compareEvery = compareEvery;
  run.levelsFrom = levelsFrom;
  run.levelsTo = levelsTo;
  if (listenerPath != nullptr) {
    const std::string why = kamata::v1::readListenerPoses(listenerPath, run.listenerPoses, run.traceRandoms);
    if (!why.empty()) {
      std::printf("ERROR: --listener-from: %s\n", why.c_str());
      return 2;
    }
    std::printf("the listener of %zu ticks from %s\n", run.listenerPoses.size(), listenerPath);
  }
  if (replayPath != nullptr) {
    if (!sourced) {
      std::printf("ERROR: --replay is for the run from sources: add --sourced\n");
      return 2;
    }
    std::vector<std::uint8_t> bytes;
    if (!kamata::v1::readFileBytes(replayPath, bytes)) {
      std::printf("SKIP: no replay at %s\n", replayPath);
      return kExitSkip;
    }
    auto opened = kamata::host::openPadDriverReplay(bytes);
    if (!opened.ok()) {
      std::printf("ERROR: the replay %s: %s\n", replayPath, opened.error.c_str());
      return 2;
    }
    run.replay = std::make_unique<kamata::host::PadDriverReplay>(std::move(opened.value));
  }
  for (const char* path : files)
    if (const int rc = runFile(path, maxCalls, timing, disc.get(), run); rc != 0) return rc;
  // A lane counts only where the oracle's own states never hold a non-finite value.
  unsigned unknown = 0;
  for (const auto& [key, count] : run.found) {
    if (run.known.count(key) != 0) continue;
    if (++unknown <= show) std::printf("Inf or NaN outside the known lanes: %s, %u ticks, first at tick %u\n", key.c_str(), count, run.foundFirstTick[key]);
  }
  std::printf("%u ticks run; replay hash %s (first tick %s); %zu known lanes (the oracle's own), %zu lanes non-finite in the free run, %u outside the known ones\n",
              run.ticks, kamata::core::toHex16(run.chain).c_str(), kamata::core::toHex16(run.firstHash).c_str(), run.known.size(), run.found.size(), unknown);
  if (run.watchLayout) std::printf("layout-independent replay hash %s\n", kamata::core::toHex16(run.chainLayout).c_str());
  if (run.watchMoved) std::printf("replay hash without the moved fields %s\n", kamata::core::toHex16(run.chainWithoutMoved).c_str());
  if (run.watchConstancy)
    for (const auto& s : run.constancy.summary())
      std::printf("constancy: %-8s %-48s %3u of %3u records change%s\n", s.external ? "External" : "Data", s.field.c_str(), s.changing, s.records,
                  s.changing != 0 ? (" (first at tick " + std::to_string(s.firstChange) + ")").c_str() : "");
  const auto libraryReport = [](const char* who, const Run::LibraryDiff& d) {
    if (d.calls == 0) std::printf("C library generator, %s: equal to the oracle's at every call\n", who);
    else std::printf("C library generator, %s: differs from the oracle's at %u calls, first at tick %u (%08x, the oracle's %08x)\n", who, d.calls, d.first, d.ours, d.theirs);
  };
  libraryReport("recording-fed run", run.libraryFree);
  if (run.sourced) libraryReport("run from sources", run.librarySourced);
  if (run.sourced) {
    std::vector<std::pair<std::uint32_t, std::string>> order;
    for (const auto& [key, v] : run.diverged) order.emplace_back(v.first, key);
    std::sort(order.begin(), order.end());
    std::printf("replay hash without the skipped fields: recording-fed %s, from sources %s (%s)\n", kamata::core::toHex16(run.chainFree).c_str(), kamata::core::toHex16(run.chainSourced).c_str(),
                run.chainFree == run.chainSourced ? "EQUAL" : "differ");
    std::printf("the run from sources against the recording-fed run: %zu fields differ at some tick (first tick, ticks that differ, field, example)\n", order.size());
    for (const auto& [first, key] : order) std::printf("  %6u %6u  %-60s %s\n", first, run.diverged[key].ticks, key.c_str(), run.diverged[key].example.c_str());
  }
  if (run.sourced) {
    std::printf("stream events of the run from sources (the set-up's at tick 0):");
    for (const auto& [name, n] : run.sourced->streamEventCounts()) std::printf(" %s %u,", name.c_str(), n);
    std::printf("\n");
    for (const std::string& line : run.sourced->streamEventLog()) std::printf("  stream event: %s\n", line.c_str());
  }
  if (run.refused) std::printf("a function of the tree refused at tick %u: %s\n", run.refusalTick, run.refusal.c_str());
  if (timing && !run.stepMicroseconds.empty()) {
    std::vector<double> t = run.stepMicroseconds;
    std::vector<std::size_t> slowest(t.size());
    for (std::size_t i = 0; i < slowest.size(); ++i) slowest[i] = i;
    std::partial_sort(slowest.begin(), slowest.begin() + std::min<std::size_t>(5, slowest.size()), slowest.end(), [&](std::size_t a, std::size_t b) { return t[a] > t[b]; });
    std::sort(t.begin(), t.end());
    double sum = 0;
    for (double v : t) sum += v;
    const auto at = [&](double q) { return t[std::min(t.size() - 1, static_cast<std::size_t>(q * static_cast<double>(t.size())))]; };
    std::printf("step time over %zu ticks: mean %.1f us, median %.1f, p99 %.1f, p99.9 %.1f, max %.1f (limit 250)\n", t.size(), sum / static_cast<double>(t.size()), at(0.5),
                at(0.99), at(0.999), t.back());
    std::printf("the slowest ticks (tick of the run, us):");
    for (std::size_t i = 0; i < std::min<std::size_t>(5, slowest.size()); ++i) std::printf(" %zu (%.0f)", slowest[i] + 1, run.stepMicroseconds[slowest[i]]);
    std::printf("\n");
  }
  return run.refused || unknown != 0 || run.ticks == 0 ? 1 : 0;
}
