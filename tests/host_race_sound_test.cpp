// The host's sound (src/host/race_sound.*, audio_ring.*, docs/behaviour/audio-host.md 4 to 6): a scripted list of ticks' events rendered twice gives the same blocks and the same hash,
// a different script a different one, the report comes back on the schedule the game reads it, and the ring between the tick loop and the device keeps its promises. Made-up
// samples and events: no disc, no device, no GPU.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "assets/sound/sound_envelope.h"
#include "check.h"
#include "host/audio_ring.h"
#include "host/race_sound.h"

using namespace kamata;
using namespace kamata::host;

int g_failures = 0;

namespace {

constexpr std::uint32_t kBank = 1;

SoundAssets assets() {
  SoundAssets out;
  assets::SoundSample loop, shot;
  for (int i = 0; i < 64; ++i) loop.frames.push_back(static_cast<std::int16_t>((i % 16) < 8 ? 9000 : -9000));
  loop.loopStart = 0;
  for (int i = 0; i < 300; ++i) shot.frames.push_back(static_cast<std::int16_t>(i * 20));   // 300 frames at its own rate: over in the first tick's block
  out.banks.add(kBank, {loop, shot});
  return out;
}

sim::VoiceChange fullChange(std::int32_t voice, std::uint16_t sample) {
  sim::VoiceChange c{};
  c.voice = voice;
  c.fields = {true, true, true, true, true, true, true};
  c.left = c.right = 0x3000;
  c.note = c.baseNote = 0x3C00;
  c.sample = {kBank, sample};
  c.envelope = assets::decodeEnvelopeWords(0x00FF, 0x0000);   // the fastest attack, full sustain
  return c;
}

// A tick's events: the list of what the simulation said that tick.
using Script = std::vector<sim::Events>;

Script script(std::uint16_t first) {
  Script ticks(10);
  ticks[0].sound = {sim::ReverbMode{1, 2, 0, 0}, sim::ReverbDepth{1, 3000, 3000}, sim::VoiceReverb{4, true}, fullChange(4, first), sim::VoiceKey{4, true}, fullChange(5, 1), sim::VoiceKey{5, true}};
  ticks[3].sound = {sim::MasterVolume{0, 3, 0x2000, 0x2000}};
  ticks[5].sound = {sim::VoiceKey{4, false}};
  return ticks;
}

std::uint64_t run(const Script& ticks, std::vector<sim::SoundReport>* reports = nullptr) {
  RaceSound sound(assets());
  for (const sim::Events& events : ticks) {
    sound.step(events);
    if (reports != nullptr) reports->push_back(sound.report());
  }
  CHECK(sound.ticks() == ticks.size());
  return sound.hash();
}

void theSameScriptGivesTheSameHash() {
  const std::uint64_t a = run(script(0)), b = run(script(0));
  CHECK(a == b);
  CHECK(a != run(Script(10)));      // a silent run is another hash
  CHECK(a != run(script(1)));       // the other sample: the negative control
}

void theReportComesBackAtTheEndOfTheTicksBlock() {
  std::vector<sim::SoundReport> reports;
  run(script(0), &reports);
  CHECK(reports.size() == 10);
  // Pinned tick by tick (observed once, then fixed): voice 4 loops and is keyed on at tick 0, released at tick 5 with the fastest release, so it is over inside that tick's block; voice 5
  // is a 300-frame one-shot, over inside the first block and still keyed on (3: the key held over a voice that ended). The game reads a tick late: what the report of tick t holds is
  // block t - 1's (the driver at rest at tick 0), so voice 4 is on from tick 1 to 5 and at rest (0) after its release.
  for (std::size_t t = 0; t < reports.size() && t < 10; ++t) {
    CHECK(reports[t].voices[4] == (t >= 1 && t <= 5 ? sim::kReportOn : 0));
    CHECK(reports[t].voices[5] == (t >= 1 ? sim::kReportOn | sim::kReportKeyDisagrees : 0));
    CHECK(reports[t].voices[0] == 0);
    CHECK(reports[t].voices[45] == sim::kReportOn);
  }
}

void theBlockGoesToTheRingOnceItIsOpened() {
  RaceSound sound(assets());
  AudioRing ring(kRingFrames, kRingPrimeFrames);
  sound.borrowOutput(ring);
  const Script ticks = script(0);
  for (const sim::Events& events : ticks) sound.step(events);
  CHECK(ring.overruns() == 0 && ring.queuedFrames() == 10 * audio::kFramesPerTick);
  std::vector<std::int16_t> out(audio::kFramesPerTick * 2);
  CHECK(ring.read(out) == audio::kFramesPerTick);
  bool sounded = false;
  for (const std::int16_t s : out) sounded = sounded || s != 0;
  CHECK(sounded);
  const std::uint64_t withDevice = sound.hash();
  CHECK(withDevice == run(ticks));   // the device changes nothing of what is made
  CHECK(sound.summary().find("device: 0 underruns, 0 overruns") != std::string::npos);
  sound.dropOutput();
  CHECK(sound.summary().find("device") == std::string::npos);
}

void aCaptureKeepsEveryBlockAndChangesNothingElse() {
  RaceSound sound(assets());
  std::vector<std::int16_t> kept;
  sound.captureInto(&kept);
  const Script ticks = script(0);
  for (const sim::Events& events : ticks) sound.step(events);
  CHECK(kept.size() == ticks.size() * audio::kFramesPerTick * 2);
  CHECK(sound.hash() == run(ticks));
  bool sounded = false;
  for (const std::int16_t s : kept) sounded = sounded || s != 0;
  CHECK(sounded);
}

void theSummaryNamesWhatIsNotHandled() {
  RaceSound sound(assets());
  sim::Events events;
  events.sound = {sim::StreamMemoryClip{2, 0, 4}, sim::StreamDiscPair{1}};
  sound.step(events);
  CHECK(sound.unhandled().memoryClips == 1);
  CHECK(sound.summary().find("memory clips 1") != std::string::npos);
}

// A race left through the pause menu stops what it started (D1003). The engine: after `silence` every voice is off and every stream slot idle. The race's sound: `stopAll` keeps the hash, the tick count and the ring as they were (the
// block it renders is not kept). (The driver's report still says a held key: that is the simulation's own memory, and the race that held it is dropped.)
void stopAllSilencesEveryVoiceAndTouchesNothingElse() {
  AudioEngine engine(assets());
  const Script ticks = script(0);
  SoundAdapter adapter;
  for (std::size_t t = 0; t < 3; ++t) engine.renderTick(adapter.translate(ticks[t].sound));
  bool any = false;
  for (const audio::VoiceState state : engine.voiceStates()) any = any || state != audio::VoiceState::Off;
  CHECK(any);   // voice 4 loops
  const std::uint64_t hash = engine.hash();
  engine.silence();
  for (const audio::VoiceState state : engine.voiceStates()) CHECK(state == audio::VoiceState::Off);
  for (const audio::StreamStatus& stream : engine.streamStates()) CHECK(stream.state == audio::StreamState::Idle);
  CHECK(engine.hash() == hash && engine.ticks() == 3);

  RaceSound sound(assets());
  AudioRing ring(kRingFrames, kRingPrimeFrames);
  sound.borrowOutput(ring);
  for (std::size_t t = 0; t < 3; ++t) sound.step(ticks[t]);
  const std::uint64_t soundHash = sound.hash(), queued = ring.queuedFrames();
  sound.stopAll();
  CHECK(sound.hash() == soundHash && sound.ticks() == 3 && ring.queuedFrames() == queued);
}

}  // namespace

int main() {
  theSameScriptGivesTheSameHash();
  theReportComesBackAtTheEndOfTheTicksBlock();
  theBlockGoesToTheRingOnceItIsOpened();
  aCaptureKeepsEveryBlockAndChangesNothingElse();
  theSummaryNamesWhatIsNotHandled();
  stopAllSilencesEveryVoiceAndTouchesNothingElse();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("host_race_sound: all checks passed\n");
  return 0;
}
