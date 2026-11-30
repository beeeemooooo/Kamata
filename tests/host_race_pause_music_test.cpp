// The pause menu's music (`0x212748`, docs/behaviour/race-flow.md 1; sim::stepPauseMusic): the sound page (answered every tick the menu is on it) stops the music the first time and sets `Race::musicPause`, and a resume
// that carries the menu's music word copies it into the race's track (`Race::trackChoice`, `0x1DC0B74`, which the animated props' board follows: D65) and, when the music was stopped, starts that track's stream again;
// a resume of a pause that never showed the sound page copies nothing. Then the end-to-end: the same race recorded through a sound-page pause into a replay file and played back gives the same track, the same stream
// events and the same hash. Needs the user's disc (skipped, never passed, without KAMATA_DISC_CHD or KAMATA_DISC_FOLDER: exit code 77). No window, no device.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "check.h"
#include "host/file_bytes.h"
#include "host/hash_chain.h"
#include "host/prepared_race.h"
#include "host/replay_recorder.h"
#include "host/tick_step.h"
#include "sim/pause_choice.h"
#include "sim/sim_state.h"

int g_failures = 0;

using namespace kamata;

namespace {

// Whether the last tick's sound events hold one of this kind.
template <class Event>
bool has(const host::RaceSession& session) {
  for (const sim::SoundEvent& event : session.events().sound) {
    if (std::holds_alternative<Event>(event)) return true;
  }
  return false;
}

// What a tick left that the replay must reproduce: the track, the music word, whether the stream started or stopped.
struct Seen {
  std::int32_t track = 0, musicPause = 0;
  bool started = false, stopped = false;
  bool operator==(const Seen&) const = default;
};

Seen seenOf(const host::RaceSession& session) {
  return {session.state().race.trackChoice, session.state().race.musicPause, has<sim::StreamDiscStart>(session), has<sim::StreamDiscStop>(session)};
}

}  // namespace

int main() {
  host::RaceOptions options;
  options.threads = 8;
  if (host::discPath(options).empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  const core::CounterClock clock;
  auto prepared = host::prepareRace(options, host::discPath(options), clock);
  CHECK(prepared.ok());
  if (!prepared.ok()) return 1;
  host::PreparedRace& race = prepared.value;
  host::RaceSession& session = *race.session;
  host::HashChain chain;
  std::optional<host::ReplayRecorder> recorder;   // made after the first tick, which is when the race's start words are known (the random state it began from: `SessionRecorder`)
  std::vector<Seen> seen;
  std::vector<std::uint64_t> stateHashes;   // each tick's state hash (the events' hash is not compared: a live run's pad driver records words a replay's playback does not)   // the ticks from the first pause on
  const auto step = [&](std::uint64_t tick, bool start, std::optional<sim::PauseInput> choice) {
    host::ControlState controls;
    controls.start = start;
    const host::TickResult r = host::stepTick(session, race.source, tick, chain, controls, race.sound.get(), choice);
    if (!recorder) {
      host::RaceStart start = race.source.start();
      start.config.libraryRandom = session.libraryRandomAtStart();
      recorder.emplace(start, race.source.setups());
    }
    recorder->add(r.pads, r.pause, r.introEnded);
    seen.push_back(seenOf(session));
    stateHashes.push_back(sim::stateHash(session.state()));
    return r;
  };
  std::uint64_t tick = 0;
  for (; tick < 900; ++tick) CHECK(step(tick, false, std::nullopt).kind == host::TickKind::Stepped);   // the countdown (the flyover ends at tick 720)
  const std::int32_t before = session.state().race.trackChoice;
  CHECK(session.state().race.gameMode < 2 && step(tick++, true, std::nullopt).paused && session.state().race.musicPause == 0);

  // Before the race starts (game mode below 2) nothing plays that a sound page could stop: no stop event, `musicPause` 2; the resume copies the word and starts nothing.
  CHECK(step(tick++, false, sim::PauseChoice::SoundPage).paused && !has<sim::StreamDiscStop>(session) && session.state().race.musicPause == 2 && session.state().race.trackChoice == before);
  const host::TickResult early = step(tick++, false, sim::resumeWithMusic(9));
  CHECK(early.kind == host::TickKind::Stepped && !early.paused && session.state().race.trackChoice == 9 && !has<sim::StreamDiscStart>(session));

  // Past the start (game mode 2 or more): the sound page's first tick stops the music and sets `musicPause` 1, the next sound-page ticks do not stop it again; the resume with the menu's word 7 writes the track and starts its
  // stream; a pause that never showed the sound page copies nothing.
  for (; tick < 1500; ++tick) CHECK(step(tick, false, std::nullopt).kind == host::TickKind::Stepped);
  CHECK(session.state().race.gameMode >= 2 && step(tick++, true, std::nullopt).paused && session.state().race.musicPause == 0);
  CHECK(step(tick++, false, sim::PauseChoice::SoundPage).paused && has<sim::StreamDiscStop>(session) && session.state().race.musicPause == 1 && session.state().race.trackChoice == 9);
  CHECK(step(tick++, false, sim::PauseChoice::SoundPage).paused && !has<sim::StreamDiscStop>(session) && session.state().race.musicPause == 1);
  CHECK(step(tick++, false, sim::PauseChoice::None).paused && !has<sim::StreamDiscStart>(session));
  const host::TickResult resuming = step(tick++, false, sim::resumeWithMusic(7));
  CHECK(resuming.kind == host::TickKind::Stepped && !resuming.paused && session.state().race.trackChoice == 7 && has<sim::StreamDiscStart>(session));
  for (int i = 0; i < 40; ++i) step(tick++, false, std::nullopt);
  CHECK(step(tick++, true, std::nullopt).paused && session.state().race.musicPause == 0);   // a new pause starts `musicPause` over
  CHECK(!step(tick++, false, sim::resumeWithMusic(3)).paused && session.state().race.trackChoice == 7 && !has<sim::StreamDiscStart>(session));   // the sound page was not shown: the word is not copied
  const std::uint64_t ticks = tick;
  const std::vector<Seen> liveSeen = seen;

  // The recording of that run, written and read back, plays the same: the pause byte carries the choice and the word.
  const auto replay = recorder->encode();
  CHECK(replay.ok());
  if (!replay.ok()) return g_failures == 0 ? 0 : 1;
  const std::string path = (std::filesystem::temp_directory_path() / "kamata_pause_music.krpl").string();
  CHECK(host::writeFileBytes(path, replay.value).ok());
  host::RaceOptions again = options;
  again.replay = path;
  auto played = host::prepareRace(again, host::discPath(options), clock);
  CHECK(played.ok());
  if (!played.ok()) return g_failures == 0 ? 0 : 1;
  host::HashChain replayChain;
  host::RaceSession& second = *played.value.session;
  for (std::uint64_t t = 0; t < ticks; ++t) {
    CHECK(host::stepTick(second, played.value.source, t, replayChain, std::nullopt, played.value.sound.get(), std::nullopt).kind == host::TickKind::Stepped);
    CHECK(seenOf(second) == liveSeen[static_cast<std::size_t>(t)]);
    if (sim::stateHash(second.state()) != stateHashes[static_cast<std::size_t>(t)]) {
      std::printf("first state diff at tick %llu\n", static_cast<unsigned long long>(t));
      CHECK(false);
      break;
    }
  }
  CHECK(second.state().race.trackChoice == 7);
  std::filesystem::remove(path);
  return g_failures == 0 ? 0 : 1;
}
