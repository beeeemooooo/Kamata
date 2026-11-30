// The sound of the screens before the race (src/host/flow_music.*, cinematic_music.*, register D886; docs/behaviour/cinematic.md 2.1): the cinematic screen over a made-up plan says Prepare, Start and Stop in the ticks the game's set-up
// and End step give them, and the flow's sound turns them into the music's start and stop in the mixer, one block of samples for each screen tick, into a ring that is not its own. Made-up stream bytes (a silent
// music of 40 runs): no disc, no device, no GPU.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "cinematic_test_plan.h"
#include "flow/flow.h"
#include "hold_screen.h"
#include "host/audio_ring.h"
#include "host/cinematic_flow_screen.h"
#include "host/cinematic_music.h"
#include "host/flow_music.h"
#include "host/stream_keys.h"
#include "sim/sim_data.h"

int g_failures = 0;

namespace {

using namespace kamata;
using host::MusicCue;

// Two channels of 40 runs of 0x100 bytes (0x200 a row, all-zero blocks): about 25 ticks of music, longer than the plan's cinematic (18 ticks).
host::SoundAssets musicAssets() {
  host::SoundAssets assets;
  assets.streams.add(host::streamKeyOfEntry(host::kCinematicMusicEntry), std::vector<std::uint8_t>(40 * 0x200, 0));
  return assets;
}

struct Run {
  std::vector<host::MusicMark> marks;
  std::string summary;
  std::uint64_t ringFrames = 0, ringOverruns = 0, ticks = 0;
};

// The flow of the attract's first turn over the made-up plan: a logo of one tick, the cinematic, then a title that stays. `skipAt`, when not zero, holds Start from that tick of the cinematic's own count.
Run play(std::uint64_t skipAt) {
  const ui::CinematicPlan plan = tests::makePlan();
  host::FlowMusic sound(musicAssets(), {0x1000, 0x1000});
  host::CinematicMusic sink(sound);
  host::AudioRing ring(32768, host::kRingPrimeFrames);   // room for the whole run: nothing reads it
  sound.borrowOutput(ring);
  flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
  host::CinematicFlowScreen cinematic(plan, &sink);
  flow::HoldScreen title = flow::HoldScreen::forTicks(1000);
  flow::Flow flow({.logo = logo, .cinematic = &cinematic, .title = title}, 1);
  std::uint64_t inCinematic = 0;
  Run run;
  while (run.ticks < 40 && (run.ticks == 0 || flow.mode() != flow::Mode::Title)) {
    const bool cinematicTick = flow.mode() == flow::Mode::Cinematic;
    flow.step({cinematicTick && skipAt != 0 && inCinematic >= skipAt});
    if (cinematicTick) ++inCinematic;
    sound.step();   // the race loop's call, once for each screen tick
    ++run.ticks;
  }
  run.marks = sound.marks();
  run.summary = sound.summary();
  run.ringFrames = ring.queuedFrames();
  run.ringOverruns = ring.overruns();
  return run;
}

// The cinematic's tick `n` is the flow's tick `n + 1` (the logo's one tick before it): Prepare in case 4, Start in case 5 (the stream is ready at once), Stop in the End step's tick (the 18th of the screen).
void theMusicPlaysFromTheStartToTheEndStep() {
  const Run run = play(0);
  const std::vector<host::MusicMark> want{{5, MusicCue::Prepare}, {6, MusicCue::Start}, {18, MusicCue::Stop}};
  CHECK(run.marks.size() == want.size());
  for (std::size_t i = 0; i < want.size() && i < run.marks.size(); ++i) CHECK(run.marks[i].tick == want[i].tick && run.marks[i].cue == want[i].cue);
  CHECK(run.ticks == 19);   // the logo's tick and the cinematic's 18
  CHECK(run.ringFrames == run.ticks * audio::kFramesPerTick && run.ringOverruns == 0);   // one block for each screen tick, into the ring that was lent
  // The mixer was given one start and one stop; the stream sounded in the blocks from the start's to the one before the stop's (ticks 6 to 17).
  CHECK(run.summary.find("1 stream starts, 1 stream stops") != std::string::npos);
  CHECK(run.summary.find("a stream playing in 12 blocks") != std::string::npos);
  CHECK(run.summary.find("prepare at tick 5; start at tick 6; stop at tick 18;") != std::string::npos);
}

// Start skips: the stop is said in the tick Start is read (cinematic.md 2.3) and the music is over from it on.
void startStopsTheMusicInItsTick() {
  const Run run = play(9);   // the script's 4th tick
  CHECK(run.marks.size() == 3 && run.marks[2].cue == MusicCue::Stop && run.marks[2].tick == 10);
  CHECK(run.summary.find("1 stream starts, 1 stream stops") != std::string::npos);
  CHECK(run.summary.find("a stream playing in 4 blocks") != std::string::npos);   // ticks 6 to 9
}

// A level word of 0xFFFF scales to 0x3FFF (`0x2A1010`) and goes through the voice's levels with ramp 2's level (`0x294038`): 13,013 at the options' default step; the mean of the two sides when the game is not in stereo.
void theLevelsAreTheGamesOptionsLevel() {
  sim::SoundData data;
  data.streamOptions.trackLevels[0] = 0xFFFF;
  data.rampLevels.table[2][0] = 52056;
  data.rampLevels.selector[2] = 0;
  data.stereo = 1;
  const host::MusicLevels stereo = host::cinematicMusicLevels(data);
  CHECK(stereo.left == 13013 && stereo.right == 13013);
  data.stereo = 0;
  const host::MusicLevels mono = host::cinematicMusicLevels(data);
  CHECK(mono.left == 6506 && mono.right == 6506);
  data.rampLevels.table[2][0] = 0;   // a ramp at 0 (the race's set-up leaves them so) is silent: the sound's own rule
  CHECK(host::cinematicMusicLevels(data).left == 0);
}

// The hand-over: the flow writes the lent ring while the screens run, then the race's sound writes the same ring from its first tick; nothing is dropped and the summary counts both writers.
void theRaceTakesOverTheSameRing() {
  host::AudioRing ring(32768, host::kRingPrimeFrames);
  host::FlowMusic music(musicAssets(), {0x1000, 0x1000});
  music.borrowOutput(ring);
  host::RaceSound race{host::SoundAssets{}};
  race.borrowOutput(ring);
  for (int i = 0; i < 5; ++i) music.step();
  for (int i = 0; i < 3; ++i) race.step(sim::Events{});
  CHECK(ring.queuedFrames() == 8 * audio::kFramesPerTick && ring.overruns() == 0);
  CHECK(music.summary().find("device: 0 underruns, 0 overruns") != std::string::npos && race.summary().find("device: 0 underruns, 0 overruns") != std::string::npos);
}

}  // namespace

int main() {
  theMusicPlaysFromTheStartToTheEndStep();
  startStopsTheMusicInItsTick();
  theLevelsAreTheGamesOptionsLevel();
  theRaceTakesOverTheSameRing();
  if (g_failures == 0) std::printf("host_flow_music: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
