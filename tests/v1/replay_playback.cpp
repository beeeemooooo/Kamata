// V3 and the live-against-replay check of the game's Replay (K6 M3a, docs/research/k6-modes.md 4): a replay file (`.krpl`, the only file format) is run to the end of its race, then the
// results' REPLAY choice is made (`TickInput::replayRequested`, the tick the race has left) and the game's replay plays back from the tape the race itself recorded, to its end. The host
// does not derive the tape: the race's own ticks fill it, and this tool asserts that the word stored for each recording tick is the driver word the pad driver made from the file's samples.
//
//   v1_replay_playback <file.krpl> [--expect <hash>] [--tsv <file>] [--view-presses <a,b,c,...>]
//
// Prints the chained hash of every tick's state and events (race, results, restore tick, playback: the V3 hash), and the live-against-replay table: for each recorded frame k the cars of the
// tick that stored word k (the race) against the cars of the tick that read it (the playback), by record. Exit 0 when the tape check holds and the hash is the expected one (when given),
// 1 when not, 2 an error (no disc, no replay, a refusal), 77 without the disc.
//
// `--view-presses` (D1115): on each listed playback tick (0-based, counted from the first playing tick after the Replay's start) player 0's pad has the view button down for that one tick (the pad
// is idle otherwise, so the press is a new one each time), which steps the replay camera's view 0 -> 1 -> 2 -> 3 -> 0. The tool reads the camera's view after every playback tick, prints the ticks
// spent in each view, and fails unless views 1, 2 and 3 each ran at least kMinViewTicks: the free views 2 and 3 are reached and run without a refusal (the pad is idle, so their pad branches are V0's).
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "core/hash.h"
#include "host/hash_chain.h"
#include "host/prepared_race.h"
#include "host/steady_clock.h"
#include "sim/pad_input.h"
#include "sim/race_flow_stage.h"
#include "sim/race_outcome.h"
#include "sim/race_run.h"
#include "sim/replay_step.h"

namespace {

namespace host = kamata::host;
namespace sim = kamata::sim;

constexpr std::uint64_t kMaxTicks = 100000;   // a replay that does not end within this is a defect
constexpr std::size_t kAutopilotFrames = 2;   // the last recorded frames, where the race's autopilot has driven a car the replay's rules never hand to it (D1109)
constexpr std::uint64_t kMinViewTicks = 100;   // with --view-presses: the playback ticks each of the views 1, 2 and 3 must have run
constexpr std::size_t kMaxFrames = 6000;  // the live cars are kept by frame up to here; beyond it only the counts are made

struct Findings {
  std::uint64_t liveTicks = 0, startTick = 0, playbackTicks = 0;
  std::uint64_t tapeWords = 0, tapeWrong = 0;
  std::uint64_t carsCompared = 0, carsEqual = 0, ticksAllEqual = 0;
  std::int64_t firstDifferentFrame = -1;
  std::map<std::size_t, std::uint64_t> differingBytes;   // byte offset in the car record -> the ticks it differed in
  std::map<std::size_t, std::string> firstSeen;           // byte offset -> "frame, car, live byte, replay byte" the first time it differed
  std::uint64_t viewTicks[4] = {};                        // the playback ticks that ended in each of the replay camera's views
  std::int32_t lastView = 0;
};

// The byte offsets two car records differ at, but for the spark wait (the spark trigger reads the listener's node, which is the replay camera's in a replay and the first car's in the race, D446/D449:
// a burst can start in one and not the other) and for the particle permission: the draw writes it, and the replay's camera sees the first car where the driver's view of the race does not, so the
// playback grants it a permission the race's own tick left at 0 (the oracle's replay recording has the same difference, +0xD7C of car 0 at every tick: k6-modes 4, D1109). `--strict` keeps it.
std::vector<std::size_t> differences(const sim::Car& a, const sim::Car& b, bool strict) {
  std::vector<std::size_t> at;
  const auto* x = reinterpret_cast<const unsigned char*>(&a);
  const auto* y = reinterpret_cast<const unsigned char*>(&b);
  constexpr std::size_t kPermission = offsetof(sim::Car, particlesAllowed), kSparkWait = offsetof(sim::Car, sparkWait);
  for (std::size_t i = 0; i < sizeof(sim::Car); ++i) {
    if (!strict && ((i >= kPermission && i < kPermission + sizeof(sim::Car::particlesAllowed)) || (i >= kSparkWait && i < kSparkWait + sizeof(sim::Car::sparkWait)))) continue;
    if (x[i] != y[i]) at.push_back(i);
  }
  return at;
}

}  // namespace

int main(int argc, char** argv) {
  const char *path = nullptr, *expect = nullptr, *tsv = nullptr;
  bool strict = false;    // --strict: the particle permission is compared too
  bool diffSimOnly = false;   // --diff-sim-only: a second state steps the same inputs with no view side; the first tick where the two states' hashes differ and the members that differ are printed (K6 M3c: what the view side changes)
  bool simOnly = false;   // --sim-only: the ticks run through `stepRaceTick` alone, with no view side (a diagnosis: the hash is not the V3 hash)
  std::set<std::uint64_t> viewPresses;   // --view-presses: the playback ticks with the view button down
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--view-presses") == 0 && i + 1 < argc) {
      for (const char* p = argv[++i]; *p != '\0';) {
        char* end = nullptr;
        viewPresses.insert(std::strtoull(p, &end, 10));
        if (end == p) {
          std::printf("ERROR: --view-presses wants playback tick numbers separated by commas\n");
          return 2;
        }
        p = *end == ',' ? end + 1 : end;
      }
    }
    else if (std::strcmp(argv[i], "--expect") == 0 && i + 1 < argc) expect = argv[++i];
    else if (std::strcmp(argv[i], "--tsv") == 0 && i + 1 < argc) tsv = argv[++i];
    else if (std::strcmp(argv[i], "--sim-only") == 0) simOnly = true;
    else if (std::strcmp(argv[i], "--diff-sim-only") == 0) diffSimOnly = true;
    else if (std::strcmp(argv[i], "--strict") == 0) strict = true;
    else path = argv[i];
  }
  if (path == nullptr) {
    std::printf("usage: v1_replay_playback <file.krpl> [--expect <hash>] [--tsv <file>]\n");
    return 2;
  }
  host::RaceOptions options;
  options.replay = path;
  options.headless = true;
  const host::SteadyClock clock;
  const std::string disc = host::discPath(options);
  if (disc.empty()) {
    std::printf("SKIP: no disc\n");
    return 77;
  }
  auto race = host::prepareRace(options, disc, clock);
  if (!race.ok()) {
    std::printf("ERROR: %s\n", race.error.c_str());
    return 2;
  }
  host::RaceSession& session = *race.value.session;
  const host::RaceSource& source = race.value.source;

  std::unique_ptr<sim::SimState> ownState;
  std::unique_ptr<sim::SimData> ownData;
  sim::Events ownEvents;
  if (simOnly && session.ticks() == 0) {
    ownState = std::make_unique<sim::SimState>(session.state());
    ownData = std::make_unique<sim::SimData>(session.data());
  }
  std::unique_ptr<sim::SimState> twinState;
  std::unique_ptr<sim::SimData> twinData;
  sim::Events twinEvents;
  sim::ReplayRun twinRun;
  bool twinReported = false;
  if (diffSimOnly && !simOnly && session.ticks() == 0) {
    twinState = std::make_unique<sim::SimState>(session.state());
    twinData = std::make_unique<sim::SimData>(session.data());
  }
  const sim::SimState& stateNow = ownState ? *ownState : session.state();
  const sim::Events& eventsNow = ownState ? ownEvents : session.events();
  sim::ReplayRun ownRun;   // --sim-only's tape; otherwise the session's own is the tape (the session hands it to every tick, D1126)
  const sim::ReplayTape& tape = ownState ? ownRun.tape : session.replayTape();
  const auto replayPlaying = [&] { return ownState ? ownRun.playing : session.replayPlaying(); };
  host::HashChain chain;
  Findings found;
  std::vector<std::vector<sim::Car>> liveCars;   // by recorded frame: the 14 cars at the end of the tick that stored the frame's word
  bool requested = false, over = false, pressedStart = false;
  sim::TickInput last;
  for (std::uint64_t tick = 0; tick < kMaxTicks && !over; ++tick) {
    sim::TickInput in;
    if (tick < source.ticks()) {
      auto input = source.input(tick, std::nullopt);
      if (!input.ok()) {
        std::printf("ERROR: tick %llu: %s\n", static_cast<unsigned long long>(tick), input.error.c_str());
        return 2;
      }
      in = input.value;
      last = in;
    } else {
      // The file's records are the pad samples of the oracle's race and of its own replay after it. Kamata's race goes on through its results to its leave after the last race record, and a
      // playback reads no pad (its words are the tape's), so past the file's end the ticks are given no pads (and no Start) and the frame word goes on.
      in = last;
      in.pads = sim::PadSamples{};
      in.frameWord = last.frameWord + 1;
      last = in;
    }
    in.replay = &ownRun;   // read by --sim-only's tick; the session's ticks take the session's
    if (requested && stateNow.race.inputMode == sim::kInputPlaybackEnds && !pressedStart) {   // the recording is played out: the replay of a race that never finishes its laps waits for Start
      pressedStart = true;
      in.pads[0].present = true;
      in.pads[0].buttons = sim::kPadStartButton;
    }
    if (requested && viewPresses.count(found.playbackTicks) != 0) {   // after the file's records too: the press is given to the tick whatever the pads it came with (idle: the button was up the tick before)
      in.pads[0].present = true;
      in.pads[0].buttons = static_cast<std::uint16_t>(in.pads[0].buttons | sim::kPadViewButton);
    }
    const bool starts = !requested && sim::raceHasLeft(stateNow);   // the race has left: the results' REPLAY is chosen
    in.replayRequested = starts;
    if (starts) {
      requested = true;
      found.startTick = tick;
    }
    const std::int32_t framePlayed = stateNow.race.playbackFrame;   // the word a playing tick reads
    if (twinState && starts) *twinState = session.state();   // from the tick the Replay starts the twin has no view side: it starts from the session's state
    if (ownState) {
      ownEvents.clear();
      try {
        sim::stepRaceTick(*ownState, *ownData, session.setup().setups, in, std::nullopt, ownEvents);
      } catch (const sim::SimFault& fault) {
        std::printf("ERROR: tick %llu: %s\n", static_cast<unsigned long long>(tick), fault.what());
        return 2;
      }
      chain.add(sim::stateHash(*ownState));
      chain.add(sim::eventsHash(ownEvents));
    } else {
      // The results' REPLAY choice is the session's `startReplay`, the playing ticks its `stepReplay` (K6 H1c).
      const auto stepped = starts ? session.startReplay(in, true) : session.replayPlaying() ? session.stepReplay(in) : session.step(in);
      if (!stepped.ok()) {
        std::printf("ERROR: %s\n", stepped.error.c_str());
        return 2;
      }
      chain.add(stepped.value.state);
      chain.add(stepped.value.events);
    }
    if (twinState) {
      sim::TickInput twinIn = in;
      twinIn.replay = &twinRun;
      twinEvents.clear();
      try {
        sim::stepRaceTick(*twinState, *twinData, session.setup().setups, twinIn, std::nullopt, twinEvents);
      } catch (const sim::SimFault& fault) {
        std::printf("ERROR: twin tick %llu: %s\n", static_cast<unsigned long long>(tick), fault.what());
        return 2;
      }
      if (requested && (!twinReported || tick % 600 == 0 || (requested && !replayPlaying())) && sim::stateHash(*twinState) != sim::stateHash(session.state())) {
        twinReported = true;
        const sim::SimState& a = session.state();
        const sim::SimState& b = *twinState;
        std::printf("first tick where the state hash differs with and without the view side: %llu (%s)\n", static_cast<unsigned long long>(tick), requested ? "playback" : "race");
        const auto member = [&](const char* name, const void* x, const void* y, std::size_t size) { if (std::memcmp(x, y, size) != 0) std::printf("  differs: %s\n", name); };
        member("race", &a.race, &b.race, sizeof a.race);
        member("words", &a.words, &b.words, sizeof a.words);
        member("status", &a.status, &b.status, sizeof a.status);
        member("playerSeconds", &a.playerSeconds, &b.playerSeconds, sizeof a.playerSeconds);
        member("pads", &a.pads, &b.pads, sizeof a.pads);
        member("libraryRandom", &a.libraryRandom, &b.libraryRandom, sizeof a.libraryRandom);
        member("particles", &a.particles, &b.particles, sizeof a.particles);
        member("facts", &a.facts, &b.facts, sizeof a.facts);
        member("end", &a.end, &b.end, sizeof a.end);
        member("intro", &a.intro, &b.intro, sizeof a.intro);
        member("sound", &a.sound, &b.sound, sizeof a.sound);
        for (std::size_t c = 0; c < a.cars.size(); ++c) {
          for (const std::size_t at : differences(a.cars[c], b.cars[c], true)) std::printf("  car %zu byte %zu\n", c, at);
        }
        std::printf("  (offsets: particlesAllowed %zu, sparkWait %zu, tint %zu)\n", offsetof(sim::Car, particlesAllowed), offsetof(sim::Car, sparkWait), offsetof(sim::Car, tint));
      }
    }
    const sim::SimState& state = stateNow;
    for (const sim::RecordedPadWord& word : eventsNow.recordedPads) {   // the tape against the driver word of the pad driver
      ++found.tapeWords;
      if (tape.wordAt(word.player, word.frame) != word.word || word.word != state.words.padWord[word.player]) ++found.tapeWrong;
      if (word.player == 0 && static_cast<std::size_t>(word.frame) < kMaxFrames) {
        if (liveCars.size() <= static_cast<std::size_t>(word.frame)) liveCars.resize(static_cast<std::size_t>(word.frame) + 1);
        liveCars[static_cast<std::size_t>(word.frame)].assign(state.cars.begin(), state.cars.end());
      }
    }
    if (!requested) {
      ++found.liveTicks;
    } else if (!starts) {
      ++found.playbackTicks;
      if (!ownState) {
        found.lastView = session.viewRun().demo.mode;
        if (found.lastView >= 0 && found.lastView < 4) ++found.viewTicks[found.lastView];
      }
      if (framePlayed >= 0 && static_cast<std::size_t>(framePlayed) < liveCars.size() && !liveCars[static_cast<std::size_t>(framePlayed)].empty()) {
        bool all = true;
        for (std::size_t c = 0; c < state.cars.size(); ++c) {
          const std::vector<std::size_t> d = differences(liveCars[static_cast<std::size_t>(framePlayed)][c], state.cars[c], strict);
          ++found.carsCompared;
          if (d.empty()) {
            ++found.carsEqual;
          } else {
            all = false;
            for (const std::size_t at : d) {
              ++found.differingBytes[at];
              if (found.firstSeen.find(at) == found.firstSeen.end()) {
                char text[96];
                std::snprintf(text, sizeof text, "frame %d car %zu live %02X replay %02X", framePlayed, c, reinterpret_cast<const unsigned char*>(&liveCars[static_cast<std::size_t>(framePlayed)][c])[at], reinterpret_cast<const unsigned char*>(&state.cars[c])[at]);
                found.firstSeen[at] = text;
              }
            }
          }
        }
        if (all) ++found.ticksAllEqual;
        else if (found.firstDifferentFrame < 0) found.firstDifferentFrame = framePlayed;
      }
    }
    if (requested && !replayPlaying() && !starts) over = true;   // the replay ended: the game is back at the results
  }
  const std::string hash = kamata::core::toHex16(chain.value());
  std::printf("%llu live ticks, replay asked %s%llu, %llu playback ticks, the replay %s; V3 hash %s\n", static_cast<unsigned long long>(found.liveTicks), requested ? "at tick " : "never ", static_cast<unsigned long long>(found.startTick),
              static_cast<unsigned long long>(found.playbackTicks), over ? "ended" : "did not end", hash.c_str());
  std::printf("tape: %llu words, %llu differ from the pad driver's word\n", static_cast<unsigned long long>(found.tapeWords), static_cast<unsigned long long>(found.tapeWrong));
  std::printf("live against replay: %llu of %llu car records equal, %llu playback ticks with all 14 cars equal; first different frame %lld; %zu byte offsets differ\n",
              static_cast<unsigned long long>(found.carsEqual), static_cast<unsigned long long>(found.carsCompared), static_cast<unsigned long long>(found.ticksAllEqual),
              static_cast<long long>(found.firstDifferentFrame), found.differingBytes.size());
  std::printf("replay camera views: %llu ticks in view 0, %llu in view 1, %llu in view 2, %llu in view 3; the last tick in view %d%s\n", static_cast<unsigned long long>(found.viewTicks[0]), static_cast<unsigned long long>(found.viewTicks[1]),
              static_cast<unsigned long long>(found.viewTicks[2]), static_cast<unsigned long long>(found.viewTicks[3]), static_cast<int>(found.lastView), ownState ? " (not read: --sim-only)" : "");
  if (tsv != nullptr) {
    if (std::FILE* out = std::fopen(tsv, "w")) {
      std::fprintf(out, "byte offset\tticks differing\tfirst\n");
      for (const auto& [at, count] : found.differingBytes) std::fprintf(out, "0x%zX\t%llu\t%s\n", at, static_cast<unsigned long long>(count), found.firstSeen[at].c_str());
      std::fclose(out);
    }
  }
  if (!over || found.tapeWrong != 0 || found.tapeWords == 0) return 1;
  if (!viewPresses.empty() && (ownState || found.viewTicks[1] < kMinViewTicks || found.viewTicks[2] < kMinViewTicks || found.viewTicks[3] < kMinViewTicks)) {
    std::printf("FAIL: the view presses did not run each of the views 1, 2 and 3 for %llu playback ticks\n", static_cast<unsigned long long>(kMinViewTicks));
    return 1;
  }
  if (!simOnly && found.firstDifferentFrame >= 0 && static_cast<std::size_t>(found.firstDifferentFrame) + kAutopilotFrames < liveCars.size()) {   // the last two recorded frames are the autopilot's (D1109)
    std::printf("FAIL: the playback's cars differ from the race's at frame %lld, before the last two recorded frames\n", static_cast<long long>(found.firstDifferentFrame));
    return 1;
  }
  if (expect != nullptr && hash != expect) {
    std::printf("EXPECT FAIL: the hash is %s, not %s\n", hash.c_str(), expect);
    return 1;
  }
  return 0;
}
