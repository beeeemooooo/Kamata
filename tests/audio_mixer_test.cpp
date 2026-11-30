// The mixer (src/audio) over made-up samples: where a voice is at a pitch, a loop and a one-shot's end, the envelope's lengths as docs/behaviour/audio-mixer.md 4 gives them, the
// levels and the bus, the voice read-back, and that the same commands give the same hash. No byte of the game is in it.
#include <array>
#include <cstdint>
#include <cstdio>
#include <map>
#include <vector>

#include "assets/sound/sound_sample.h"
#include "audio/command.h"
#include "audio/mixer.h"
#include "audio/envelope_run.h"
#include "audio/output_hash.h"
#include "audio/pitch.h"
#include "audio/timing.h"
#include "check.h"
#include "core/hash.h"

using namespace kamata;
using namespace kamata::audio;

int g_failures = 0;

namespace {

class TestSource final : public SampleSource {
 public:
  void add(std::uint32_t bank, std::uint32_t index, std::vector<std::int16_t> frames, std::optional<std::uint32_t> loopStart = std::nullopt) {
    assets::SoundSample sample;
    sample.frames = std::move(frames);
    sample.loopStart = loopStart;
    samples_[{bank, index}] = std::move(sample);
  }

  const assets::SoundSample* find(core::SampleRef ref) const override {
    const auto it = samples_.find({ref.bank, ref.sample});
    return it == samples_.end() ? nullptr : &it->second;
  }

 private:
  std::map<std::pair<std::uint32_t, std::uint32_t>, assets::SoundSample> samples_;
};

StartVoice start(std::uint32_t voice, std::uint32_t sample, std::uint16_t pitch = 0x1000) {
  StartVoice command;
  command.voice = voice;
  command.sample = core::SampleRef{1, static_cast<std::uint16_t>(sample)};
  command.pitch = PitchRatio{pitch};
  command.left = kFullLevel;
  command.right = kFullLevel;
  command.envelope.sustainLevel = 15;  // full: a decay that crosses nothing
  return command;
}

// The left channel of a render.
std::vector<std::int32_t> left(std::span<const std::int16_t> out) {
  std::vector<std::int32_t> result;
  for (std::size_t i = 0; i < out.size(); i += 2) result.push_back(out[i]);
  return result;
}

std::vector<std::int32_t> renderLeft(Mixer& mixer, std::initializer_list<Command> commands, std::uint32_t frames) {
  const std::vector<Command> list(commands);
  return left(mixer.render(list, frames));
}

using Frames = std::vector<std::int32_t>;

void anImpulseKeepsItsPlaceAtUnitPitch() {
  TestSource source;
  source.add(1, 0, {0, 0, 0, 0, 1000, 0, 0, 0});
  Mixer mixer(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(mixer, {start(0, 0)}, 8) == Frames{0, 0, 0, 0, 1000, 0, 0, 0}));
  // Both sides get it at full level, and an unplayed voice adds nothing.
  Mixer both(source, nullptr, MixerOutput::Flat);
  const std::vector<Command> commands = {start(0, 0)};
  const auto out = both.render(commands, 6);
  CHECK(out.size() == 12 && out[8] == 1000 && out[9] == 1000);
}

void pitchIsTheGames4_12Ratio() {
  TestSource source;
  source.add(1, 0, {0, 0, 0, 0, 1000, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
  Mixer twice(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(twice, {start(0, 0, 0x2000)}, 8) == Frames{0, 0, 1000, 0, 0, 0, 0, 0}));
  // Half speed: every frame twice, and between them the straight line.
  Mixer half(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(half, {start(0, 0, 0x800)}, 10) == Frames{0, 0, 0, 0, 0, 0, 0, 500, 1000, 500}));
  // A pitch changed with the start is the pitch from the first frame.
  Mixer changed(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(changed, {start(0, 0), ChangeVoice{0, PitchRatio{0x2000}, std::nullopt, std::nullopt}}, 4) == Frames{0, 0, 1000, 0}));
  // One changed on the way moves the rest only: two frames at unit (positions 0 and 1), then double (2 and 4).
  Mixer later(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(later, {start(0, 0)}, 2) == Frames{0, 0}));
  CHECK((renderLeft(later, {ChangeVoice{0, PitchRatio{0x2000}, std::nullopt, std::nullopt}}, 2) == Frames{0, 1000}));
}

void aLoopRepeatsFromItsStart() {
  TestSource source;
  source.add(1, 0, {100, 200, 300, 400, 500, 600}, 2u);
  Mixer mixer(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(mixer, {start(0, 0)}, 12) == Frames{100, 200, 300, 400, 500, 600, 300, 400, 500, 600, 300, 400}));
  CHECK(mixer.voiceStates()[0] == VoiceState::Sounding);
  // A step past the end lands the same distance into the loop, even more than one length past.
  Mixer fast(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(fast, {start(0, 0, 0x5000)}, 3) == Frames{100, 600, 300}));
  // The last frame of a loop reads the loop's first for the straight line between.
  Mixer half(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(half, {start(0, 0, 0x800)}, 12)[11] == 600 + (300 - 600) / 2));
}

void aOneShotEndsAndItsVoiceTurnsOff() {
  TestSource source;
  source.add(1, 0, {100, 200, 300, 400, 500});
  Mixer mixer(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(mixer, {start(0, 0)}, 3) == Frames{100, 200, 300}));
  CHECK(mixer.voiceStates()[0] == VoiceState::Sounding);
  CHECK((renderLeft(mixer, {}, 4) == Frames{400, 500, 0, 0}));
  CHECK(mixer.voiceStates()[0] == VoiceState::Off);
  // It ends on the frame that reads the last one, so a render of exactly its length leaves it off.
  Mixer exact(source, nullptr, MixerOutput::Flat);
  renderLeft(exact, {start(7, 0)}, 5);
  CHECK(exact.voiceStates()[7] == VoiceState::Off);
  // A sample with no frames plays nothing and is off after the first frame.
  source.add(1, 1, {});
  Mixer empty(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(empty, {start(0, 1)}, 2) == Frames{0, 0}));
  CHECK(empty.voiceStates()[0] == VoiceState::Off);
}

void theAttackIsAsLongAsItsRateSays() {
  // 4.2: attack rate 8 is 4 frames, linear; the last of them is the full level.
  TestSource source;
  source.add(1, 0, std::vector<std::int16_t>(32, 20000), 0u);
  StartVoice linear = start(0, 0);
  linear.envelope.attackRate = 8;
  Mixer a(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(a, {linear}, 6) == Frames{5000, 10000, 15000, 20000, 20000, 20000}));
  // The exponential shape comes in faster first (4.3: the curve 1 - (1 - x)^2): 7/16, 12/16, 15/16, 1.
  linear.envelope.attackCurve = core::EnvelopeCurve::Exponential;
  Mixer b(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(b, {linear}, 5) == Frames{8750, 15000, 18750, 20000, 20000}));
}

void theDecayEndsAtTheSustainLevel() {
  // 4.4: decay rate 1 crosses the whole range in 16 frames; to a sustain level of 7 (half) it is 8, exponential (the curve 1 - (1 - x)^2 from full to half).
  TestSource source;
  source.add(1, 0, std::vector<std::int16_t>(40, 16000), 0u);
  StartVoice command = start(0, 0);
  command.envelope.decayRate = 1;
  command.envelope.sustainLevel = 7;
  command.envelope.sustainDirection = core::EnvelopeDirection::Fall;
  command.envelope.sustainRate = 127;  // held for all that matters here
  Mixer mixer(source, nullptr, MixerOutput::Flat);
  const Frames out = renderLeft(mixer, {command}, 12);
  CHECK(out[0] == 16000);                       // the attack's one frame
  CHECK(out[1] == 14125);                       // 1/8 of the way: the curve 1 - (1 - 1/8)^2 = 15/64 of the fall of 8000
  CHECK(out[8] == 8000 && out[9] == 8000 && out[11] == 8000);
  for (std::size_t i = 2; i <= 8; ++i) CHECK(out[i] < out[i - 1]);
}

void theReleaseIsAsLongAsItsRateSays() {
  // 4.5: release rate 3 is 16 frames from the full level, linear, down to silence; the voice is off at the frame it gets there.
  TestSource source;
  source.add(1, 0, std::vector<std::int16_t>(64, 20000), 0u);
  StartVoice command = start(0, 0);
  command.envelope.releaseRate = 3;
  Mixer mixer(source, nullptr, MixerOutput::Flat);
  renderLeft(mixer, {command}, 4);
  const Frames out = renderLeft(mixer, {ReleaseVoice{0}}, 8);
  CHECK(out[0] == 18750 && out[1] == 17500 && out[7] == 10000);
  CHECK(mixer.voiceStates()[0] == VoiceState::Releasing);
  const Frames rest = renderLeft(mixer, {}, 8);
  CHECK(rest[0] == 8750 && rest[7] == 0);
  CHECK(mixer.voiceStates()[0] == VoiceState::Off);
  CHECK((renderLeft(mixer, {}, 2) == Frames{0, 0}));

  // The release begins where the envelope is: halfway up a slow attack it starts from half.
  StartVoice slow = start(1, 0);
  slow.envelope.attackRate = 16;  // 16 frames
  slow.envelope.releaseRate = 3;
  Mixer midway(source, nullptr, MixerOutput::Flat);
  renderLeft(midway, {slow}, 8);  // the level is 8/16
  const Frames fall = renderLeft(midway, {ReleaseVoice{1}}, 8);  // half the range: 8 frames
  CHECK(fall[0] == 20000 * 7 / 16 && fall[7] == 0);
  CHECK(midway.voiceStates()[1] == VoiceState::Off);
}

void theSustainMovesTheLevelHeld() {
  // 4.4: sustain rate 0 crosses the range in 8 frames, falling from full: a quarter in two.
  TestSource source;
  source.add(1, 0, std::vector<std::int16_t>(40, 16000), 0u);
  StartVoice command = start(0, 0);
  command.envelope.sustainDirection = core::EnvelopeDirection::Fall;
  Mixer mixer(source, nullptr, MixerOutput::Flat);
  const Frames out = renderLeft(mixer, {command}, 12);
  CHECK(out[0] == 16000 && out[1] == 14000 && out[2] == 12000 && out[8] == 0 && out[9] == 0);
  CHECK(mixer.voiceStates()[0] == VoiceState::Sounding);  // silent, and still held until it is released
}

void levelsMasterAndTheBus() {
  TestSource source;
  source.add(1, 0, {1000, 1000, 1000, 1000}, 0u);
  StartVoice command = start(0, 0);
  command.left = -kFullLevel;
  command.right = 0;
  Mixer mixer(source, nullptr, MixerOutput::Flat);
  const std::vector<Command> list = {command};
  auto out = mixer.render(list, 2);
  CHECK(out[0] == -1000 && out[1] == 0 && out[2] == -1000 && out[3] == 0);
  // Changing one level leaves the other.
  const std::vector<Command> change = {ChangeVoice{0, std::nullopt, std::int16_t{kFullLevel}, std::nullopt}};
  out = mixer.render(change, 1);
  CHECK(out[0] == 1000 && out[1] == 0);
  // The master level is full at the start, and scales the bus.
  const std::vector<Command> master = {SetMasterVolume{0, kFullLevel}};
  out = mixer.render(master, 1);
  CHECK(out[0] == 0 && out[1] == 0);
  // Voices add, and the bus saturates at 16 bits.
  TestSource loud;
  loud.add(1, 0, {30000, -30000}, 0u);
  loud.add(1, 1, {30000, -30000}, 0u);
  Mixer clipped(loud, nullptr, MixerOutput::Flat);
  const std::vector<Command> two = {start(0, 0), start(1, 1)};
  out = clipped.render(two, 2);
  CHECK(out[0] == 32767 && out[2] == -32768);
}

void commandsOfAVoiceThatIsNotThereAreIgnored() {
  TestSource source;
  source.add(1, 0, {100, 100, 100, 100}, 0u);
  Mixer mixer(source, nullptr, MixerOutput::Flat);
  const std::vector<Command> list = {start(kVoiceCount, 0), start(0, 99), ChangeVoice{3, PitchRatio{0x2000}, std::nullopt, std::nullopt}, ReleaseVoice{3}, StopVoice{3}};
  mixer.render(list, 1);
  CHECK(mixer.ignored().badVoice == 1 && mixer.ignored().missingSample == 1 && mixer.ignored().badHalf == 0 && mixer.ignored().unknownPreset == 0);  // a change, a release and a stop of an idle voice are not errors
  for (const VoiceState state : mixer.voiceStates()) CHECK(state == VoiceState::Off);

  // A stop is at once; a start on a playing voice begins again.
  Mixer running(source, nullptr, MixerOutput::Flat);
  renderLeft(running, {start(5, 0)}, 1);
  CHECK(running.voiceStates()[5] == VoiceState::Sounding);
  CHECK((renderLeft(running, {StopVoice{5}}, 1) == Frames{0}));
  CHECK(running.voiceStates()[5] == VoiceState::Off);
  CHECK((renderLeft(running, {start(5, 0)}, 2) == Frames{100, 100}));
}

void aMissingSampleSilencesTheVoice() {
  TestSource source;
  source.add(1, 0, {100, 100, 100, 100}, 0u);
  Mixer mixer(source, nullptr, MixerOutput::Flat);
  renderLeft(mixer, {start(4, 0)}, 1);
  CHECK(mixer.voiceStates()[4] == VoiceState::Sounding);
  renderLeft(mixer, {start(4, 9)}, 1);  // the sample is not there: what the voice played stops
  CHECK(mixer.voiceStates()[4] == VoiceState::Off && mixer.ignored().missingSample == 1);
  // A loop start past the end is a sample that plays once (behaviour 3.3).
  source.add(1, 1, {100, 200}, 5u);
  Mixer once(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(once, {start(0, 1)}, 3) == Frames{100, 200, 0}));
}

void aNegativeLevelInvertsAndAReleaseWithAStartIsSilent() {
  TestSource source;
  source.add(1, 0, {1000, 1000, 1000, 1000}, 0u);
  StartVoice command = start(0, 0);
  command.left = -4524;
  Mixer mixer(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(mixer, {command}, 1) == Frames{-276}));  // 1000 * -4524 / 0x3FFF, toward zero: inverted, not clamped to silence
  // Commands run in order: a release after a start in one tick ends the voice before its first frame (behaviour 4.5).
  Mixer same(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(same, {start(0, 0), ReleaseVoice{0}}, 2) == Frames{0, 0}));
  CHECK(same.voiceStates()[0] == VoiceState::Off);
}

void pitchOfANoteIsTheDriversArithmetic() {
  // 4.12 ratios against the tone's centre, as the game's driver makes them (audio-host.md 1.4, audio-mixer.md 3.1): 1:1 at the same note, exact at the octaves, a fine step 1/128 semitone and the
  // low byte of a note two semitones wide. The expected numbers come from an independent rebuild of the driver's note-to-pitch routine (a script over its two tables), not from this code.
  CHECK(pitchOfNote(60, 0, 60, 0) == 0x1000);
  CHECK(pitchOfNote(72, 0, 60, 0) == 0x2000);
  CHECK(pitchOfNote(48, 0, 60, 0) == 0x0800);
  CHECK(pitchOfNote(67, 0, 60, 0) == 6137);
  CHECK(pitchOfNote(59, 0, 60, 0) == 3866);
  CHECK(pitchOfNote(60, 64, 60, 0) == 4216);    // half a semitone
  CHECK(pitchOfNote(60, 128, 60, 0) == 4340);   // 0x80 is a whole semitone: the old reading, 1/256, played it at half the step
  CHECK(pitchOfNote(60, 128, 60, 0) == pitchOfNote(61, 0, 60, 0));
  CHECK(pitchOfNote(60, 255, 60, 0) == 4595);
  CHECK(pitchOfNote(60, 0, 60, 128) == 4340);   // the tone's fine part adds to the note's, as the driver does
  CHECK(pitchOfNote(61, 100, 60, 200) == 4969);   // the two fine parts add and carry into the semitones
  CHECK(pitchOfNote(0, 0, 60, 0) == 128);
  CHECK(pitchOfNote(84, 0, 60, 0) == 0x3FFF && pitchOfNote(255, 0, 0, 0) == 0x3FFF);   // the driver's ceiling
  // The whole domain, one number: every note 0 to 127 and fine 0 to 255 against two centres.
  std::uint64_t sum = 0, mix = 0;
  for (const auto centre : {std::pair<std::uint8_t, std::uint8_t>{60, 0}, {52, 77}})
    for (unsigned note = 0; note < 128; ++note)
      for (unsigned fine = 0; fine < 256; ++fine) {
        const std::uint16_t r = pitchOfNote(static_cast<std::uint8_t>(note), static_cast<std::uint8_t>(fine), centre.first, centre.second);
        sum += r;
        mix = mix * 1000003 + r;
      }
  CHECK(sum == 552991429 && mix == 0x58cd74635bed53f9ULL);
  CHECK(pitchRatio(Pitch{PitchRatio{0xEB3}}) == 0xEB3);
  CHECK(pitchRatio(Pitch{PitchNote{72, 0, 60, 0}}) == 0x2000);  // A voice started by note plays at that ratio.
  TestSource source;
  source.add(1, 0, {0, 0, 0, 0, 1000, 0, 0, 0});
  StartVoice command = start(0, 0);
  command.pitch = PitchNote{72, 0, 60, 0};
  Mixer mixer(source, nullptr, MixerOutput::Flat);
  CHECK((renderLeft(mixer, {command}, 4) == Frames{0, 0, 1000, 0}));
}

void anEnvelopeRunDirectly() {
  // A decay that crosses nothing and a release from silence have no length: the run goes straight on.
  EnvelopeRun run;
  core::SoundEnvelope full;
  full.sustainLevel = 15;
  run.start(full);
  CHECK(run.advance() == kEnvelopeFull && run.advance() == kEnvelopeFull && !run.releasing() && !run.done());
  run.release();
  CHECK(run.releasing());
  EnvelopeRun fresh;
  fresh.start(full);
  fresh.release();  // before its first frame the level is silence
  CHECK(fresh.done() && fresh.advance() == 0);
  EnvelopeRun idle;
  CHECK(idle.done());
  // A rate past its range reads as its last value.
  core::SoundEnvelope wild = full;
  wild.releaseRate = 200;
  EnvelopeRun slow;
  slow.start(wild);
  slow.advance();
  slow.release();
  CHECK(slow.advance() == kEnvelopeFull && !slow.done());  // 2^30 frames long
}

void theSameCommandsGiveTheSameHash() {
  TestSource source;
  source.add(1, 0, {100, 4000, -3000, 500, 20, 7}, 1u);
  const auto run = [&source](std::uint16_t pitch) {
    Mixer mixer(source, nullptr, MixerOutput::Flat);
    std::uint64_t hash = core::kFnvOffset;
    for (int tick = 0; tick < 4; ++tick) {
      std::vector<Command> commands;
      if (tick == 0) commands.push_back(start(2, 0, pitch));
      if (tick == 2) commands.push_back(ReleaseVoice{2});
      hash = hashOutput(mixer.render(commands, kFramesPerTick), hash);
    }
    return hash;
  };
  CHECK(run(0x1234) == run(0x1234));
  // A literal, so every compiler and the sanitiser check the same number (this made-up script of commands has no other reference): FNV-1a 64 of the mixed samples.
  CHECK(run(0x1234) == 0xD98966AEC7B9567Dull);
  CHECK(run(0x1234) != run(0x1235));
  // The hash is of little-endian 16-bit bytes: two samples are four bytes of FNV-1a.
  const std::array<std::int16_t, 2> samples = {0x0102, -2};
  const std::array<std::uint8_t, 4> bytes = {0x02, 0x01, 0xFE, 0xFF};
  CHECK(hashOutput(samples) == core::fnv1a64(bytes.data(), bytes.size()));
}

// A render's samples as a vector (the mixer's span is valid only until the next call).
std::vector<std::int16_t> renderCopy(Mixer& mixer, const std::vector<Command>& commands, std::uint32_t frames) {
  const auto out = mixer.render(commands, frames);
  return {out.begin(), out.end()};
}

// The game's output stage (behaviour 5.1): a constant dies away, a square wave of 1 kHz loses only a little of its flat tops, the first frame is the input, and the state crosses
// renders (two of 400 frames are one of 800). The flat stage is the plain sum.
void theGameOutputStageIsAHighPass() {
  TestSource source;
  source.add(1, 0, {10000}, 0u);  // a constant, looped
  const std::vector<Command> on = {start(0, 0)};
  Mixer flat(source, nullptr, MixerOutput::Flat);
  const auto flatOut = renderCopy(flat, on, 4800);
  CHECK(flatOut[0] == 10000 && flatOut[2 * 4799] == 10000);
  Mixer game(source, nullptr, MixerOutput::Game);
  const auto held = renderCopy(game, on, 480);
  CHECK(held[0] == 10000);                                // the first frame: nothing has been held yet
  CHECK(held[2 * 479] > 600 && held[2 * 479] < 1200);     // 480 frames on, a constant has fallen to exp(-0.0050 x 480) = 0.09 of 10,000
  std::int16_t last = 0;
  for (int block = 0; block < 20; ++block) last = renderCopy(game, {}, 4800)[2 * 4799];  // (the constant goes on: the loop is not stopped)
  CHECK(last >= -1 && last <= 1);                         // DC is gone, with no offset left by the rounding
  // A square wave of 1 kHz (24 frames up, 24 down): the flat tops decay by exp(-0.0050 x 24) = 0.887 at most, so a top near its end is 8,700 to 9,700 after the first periods (the droop's taps spare the frames two away from an edge).
  TestSource tone;
  std::vector<std::int16_t> wave(48);
  for (std::size_t i = 0; i < wave.size(); ++i) wave[i] = static_cast<std::int16_t>(i < 24 ? 10000 : -10000);
  tone.add(1, 0, wave, 0u);
  Mixer square(tone, nullptr, MixerOutput::Game);
  renderCopy(square, on, 480);
  const auto tops = renderCopy(square, {}, 48);
  CHECK(tops[2 * 21] > 8700 && tops[2 * 21] < 9700 && tops[2 * 45] < -8700 && tops[2 * 45] > -9700);
  // Blocks: two of 400 frames are one of 800.
  Mixer whole(tone, nullptr, MixerOutput::Game), pieces(tone, nullptr, MixerOutput::Game);
  const auto one = renderCopy(whole, on, 800);
  auto both = renderCopy(pieces, on, 400);
  const auto second = renderCopy(pieces, {}, 400);
  both.insert(both.end(), second.begin(), second.end());
  CHECK(one == both);
}

// The treble droop (behaviour 5.3): a sine of 12 kHz loses 1.8 dB (a ratio of 0.814, the taps' own arithmetic); the flat stage keeps
// the sine's peak.
void theGameOutputStageDroopsTheTreble() {
  TestSource source;
  std::vector<std::int16_t> sine(48);  // 12 kHz at 48 kHz: the period is 4 frames
  for (std::size_t i = 0; i < sine.size(); ++i) sine[i] = static_cast<std::int16_t>((i % 4 == 1 ? 10000 : (i % 4 == 3 ? -10000 : 0)));
  source.add(1, 0, sine, 0u);
  const std::vector<Command> on = {start(0, 0)};
  Mixer flat(source, nullptr, MixerOutput::Flat);
  Mixer game(source, nullptr, MixerOutput::Game);
  renderCopy(flat, on, 4800);
  renderCopy(game, on, 4800);
  // 12 kHz is past the high-pass's reach: the peak of the game's stage over the flat stage's (10,000) is 0.814 within the taps' rounding.
  std::int32_t peak = 0;
  for (const std::int16_t s : renderCopy(game, {}, 480)) peak = std::max<std::int32_t>(peak, s);
  CHECK(peak > 8100 && peak < 8180);
  std::int32_t flatPeak = 0;
  for (const std::int16_t s : renderCopy(flat, {}, 480)) flatPeak = std::max<std::int32_t>(flatPeak, s);
  CHECK(flatPeak == 10000);
}

}  // namespace

int main() {
  anImpulseKeepsItsPlaceAtUnitPitch();
  pitchIsTheGames4_12Ratio();
  aLoopRepeatsFromItsStart();
  aOneShotEndsAndItsVoiceTurnsOff();
  theAttackIsAsLongAsItsRateSays();
  theDecayEndsAtTheSustainLevel();
  theReleaseIsAsLongAsItsRateSays();
  theSustainMovesTheLevelHeld();
  levelsMasterAndTheBus();
  commandsOfAVoiceThatIsNotThereAreIgnored();
  aMissingSampleSilencesTheVoice();
  aNegativeLevelInvertsAndAReleaseWithAStartIsSilent();
  pitchOfANoteIsTheDriversArithmetic();
  anEnvelopeRunDirectly();
  theSameCommandsGiveTheSameHash();
  theGameOutputStageIsAHighPass();
  theGameOutputStageDroopsTheTreble();
  if (g_failures != 0) std::printf("%d checks failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
