// The adapter from the simulation's sound events to the mixer's commands (src/host/sound_adapter.*, docs/behaviour/audio-host.md 1 and 2): each kind of event, the order a start
// needs, the restart, what is remembered between ticks, what is counted as not handled, and the read-back. Made-up events only: no disc, no GPU.
#include <array>
#include <cstdint>
#include <cstdio>
#include <variant>
#include <vector>

#include "audio/command.h"
#include "assets/sound/sound_envelope.h"
#include "check.h"
#include "host/sound_adapter.h"
#include "host/sound_start_reverb.h"
#include "host/stream_keys.h"

using namespace kamata;
using namespace kamata::host;

int g_failures = 0;

namespace {

using Events = std::vector<sim::SoundEvent>;
using Commands = std::vector<audio::Command>;
using Voices = std::array<audio::VoiceState, audio::kVoiceCount>;

constexpr std::uint16_t kAdsr1 = 0x80FF, kAdsr2 = 0x4020;

sim::VoiceChange fullChange(std::int32_t voice, core::SampleRef sample, std::int16_t level = 5000) {
  sim::VoiceChange c{};
  c.voice = voice;
  c.fields = {true, true, true, true, true, true, true};
  c.left = level;
  c.right = static_cast<std::int16_t>(level - 100);
  c.note = 0x3C80;      // note 60, a whole semitone: the low byte counts 1/128
  c.baseNote = 0x3C00;  // recorded at 60
  c.sample = sample;
  c.envelope = assets::decodeEnvelopeWords(kAdsr1, kAdsr2);
  return c;
}

using Streams = std::array<audio::StreamStatus, audio::kStreamSlotCount>;

Commands translate(SoundAdapter& adapter, const Events& events) {
  const std::span<const audio::Command> out = adapter.translate(events);
  return Commands(out.begin(), out.end());
}

template <typename T>
const T* at(const Commands& commands, std::size_t i) {
  return i < commands.size() ? std::get_if<T>(&commands[i]) : nullptr;
}

void aStartTakesItsFieldsAndItsReverb() {
  SoundAdapter adapter;
  const Commands out = translate(adapter, {sim::VoiceReverb{3, true}, fullChange(3, {7, 2}), sim::VoiceKey{3, true}});
  CHECK(out.size() == 2);   // the reverb flag, then ONE start: the changes of a voice that starts are its start
  CHECK(at<audio::SetVoiceReverb>(out, 0) != nullptr);
  const auto* start = at<audio::StartVoice>(out, 1);
  CHECK(start != nullptr);
  if (start == nullptr) return;
  CHECK(start->voice == 3 && start->sample == (core::SampleRef{7, 2}));
  CHECK(start->left == 5000 && start->right == 4900);
  CHECK(start->reverbSend);
  CHECK(start->envelope == assets::decodeEnvelopeWords(kAdsr1, kAdsr2));
  const auto* pitch = std::get_if<audio::PitchNote>(&start->pitch);
  CHECK(pitch != nullptr && pitch->note == 60 && pitch->fine == 0x80 && pitch->centreNote == 60 && pitch->centreFine == 0);   // both bytes pass as they are (playtest 5, 1)
  CHECK(adapter.counts().startWithoutFields == 0 && adapter.counts().unusedFields == 0);
}

// A change that sets one half of the envelope leaves the other half as the voice had it: the start carries both.
void aHalfOfTheEnvelopeKeepsTheOther() {
  SoundAdapter adapter;
  translate(adapter, {fullChange(4, {1, 0})});
  sim::VoiceChange half{};
  half.voice = 4;
  half.fields.attackDecay = true;
  half.envelope = assets::decodeEnvelopeWords(0x0123, 0);
  const Commands out = translate(adapter, {half, sim::VoiceKey{4, true}});
  const auto* start = at<audio::StartVoice>(out, 0);
  CHECK(start != nullptr && start->envelope == assets::decodeEnvelopeWords(0x0123, kAdsr2));
}

void aChangeOfAPlayingVoiceIsAChangeAndKeepsItsBaseNote() {
  SoundAdapter adapter;
  translate(adapter, {fullChange(5, {1, 0}), sim::VoiceKey{5, true}});
  sim::VoiceChange levels{};
  levels.voice = 5;
  levels.fields.left = true;
  levels.fields.note = true;
  levels.left = 1234;
  levels.note = 0x4000;   // no base note in this change: the one the start had
  const Commands out = translate(adapter, {levels});
  CHECK(out.size() == 1);
  const auto* change = at<audio::ChangeVoice>(out, 0);
  CHECK(change != nullptr);
  if (change == nullptr) return;
  CHECK(change->voice == 5 && change->left == 1234 && !change->right.has_value());
  const auto* pitch = change->pitch ? std::get_if<audio::PitchNote>(&*change->pitch) : nullptr;
  CHECK(pitch != nullptr && pitch->note == 64 && pitch->centreNote == 60);
}

void aSampleSentToAPlayingVoiceIsCountedNotSent() {
  SoundAdapter adapter;
  translate(adapter, {fullChange(5, {1, 0}), sim::VoiceKey{5, true}});
  sim::VoiceChange sample{};
  sample.voice = 5;
  sample.fields.sample = true;
  sample.fields.attackDecay = true;
  CHECK(translate(adapter, {sample}).empty());
  CHECK(adapter.counts().unusedFields == 1);
}

void aSameTickOffAndOnIsARestart() {
  SoundAdapter adapter;
  translate(adapter, {fullChange(9, {1, 0}), sim::VoiceKey{9, true}});
  const Commands out = translate(adapter, {sim::VoiceKey{9, false}, fullChange(9, {1, 1}, 8000), sim::VoiceKey{9, true}});
  // the release first, then the start with the new fields: a start is never missing and never before its fields
  CHECK(out.size() == 2);
  CHECK(at<audio::ReleaseVoice>(out, 0) != nullptr);
  const auto* start = at<audio::StartVoice>(out, 1);
  CHECK(start != nullptr && start->sample == (core::SampleRef{1, 1}) && start->left == 8000);
  Voices sounding{};
  sounding[9] = audio::VoiceState::Sounding;
  CHECK(adapter.report(sounding).voices[9] == sim::kReportOn);   // keyed on again
}

void aKeyOffReleasesAndAKeyOnWithoutFieldsIsCounted() {
  SoundAdapter adapter;
  const Commands out = translate(adapter, {sim::VoiceKey{2, false}, sim::VoiceKey{4, true}});
  CHECK(at<audio::ReleaseVoice>(out, 0) != nullptr && at<audio::StartVoice>(out, 1) != nullptr);
  CHECK(adapter.counts().startWithoutFields == 1);
}

void theReverbAndTheMasterKeepWhatTheyWereGiven() {
  SoundAdapter adapter;
  // The game's mode word has the clear bit (0x100) set; -1 is no mode (depths only).
  const Commands out = translate(adapter, {sim::ReverbMode{1, 0x104, 100, 200}, sim::ReverbDepth{1, 2048, 4096}, sim::ReverbMode{1, -1, 0, 0}, sim::MasterVolume{0, 1, 1000, 0}, sim::MasterVolume{1, 2, 0, 2000}});
  CHECK(out.size() == 5);
  const auto* mode = at<audio::SetReverb>(out, 0);
  CHECK(mode != nullptr && mode->half == 1 && mode->mode == 4u && mode->depthLeft == 0);
  const auto* depth = at<audio::SetReverb>(out, 1);
  CHECK(depth != nullptr && depth->half == 1 && !depth->mode && depth->depthLeft == 2048 && depth->depthRight == 4096);   // depths only: the mixer's half keeps its mode and its tail
  const auto* none = at<audio::SetReverb>(out, 2);
  CHECK(none != nullptr && !none->mode && none->depthLeft == 2048);
  const auto* left = at<audio::SetMasterVolume>(out, 3);
  CHECK(left != nullptr && left->left == 1000 && left->right == audio::kFullLevel);
  const auto* right = at<audio::SetMasterVolume>(out, 4);
  CHECK(right != nullptr && right->left == 1000 && right->right == 2000);
}

// Only the clear bit (0x100) is the game's own: any other bit stays in the number, so the mixer does not know the mode and counts it (it is not read as mode 4).
void aStrayBitInTheModeWordMakesAnUnknownMode() {
  SoundAdapter adapter;
  const Commands out = translate(adapter, {sim::ReverbMode{0, 0x204, 0, 0}, sim::ReverbMode{0, 0x1104, 0, 0}});
  const auto* stray = at<audio::SetReverb>(out, 0);
  CHECK(stray != nullptr && stray->mode == 0x204u);   // not 4
  const auto* high = at<audio::SetReverb>(out, 1);
  CHECK(high != nullptr && high->mode == 0x1004u);    // the clear bit goes, the other stays
}

// The game starts its sound with mode 2 on the first half and 3 on the second (0x295AF8): the one place the numbers are written.
void theGamesSoundStartIsModeTwoAndThree() {
  CHECK(host::kSoundStartReverbModes[0] == 2 && host::kSoundStartReverbModes[1] == 3);
  const auto start = host::soundStartReverb();
  CHECK(std::get<audio::SetReverb>(start[0]) == (audio::SetReverb{2, 0, 0, 0}) && std::get<audio::SetReverb>(start[1]) == (audio::SetReverb{3, 0, 0, 1}));
}

void whatIsNotHandledIsCounted() {
  SoundAdapter adapter;
  const Commands out = translate(adapter, {sim::StreamMemoryClip{2, 0x1000, 4}, sim::StreamClip{7, 1, 4}, sim::VoiceKey{99, true}, sim::ReverbMode{5, 0, 0, 0}});
  CHECK(out.empty());   // the memory clip stops a slot that plays nothing (no package is bound): no command
  CHECK(adapter.counts().memoryClips == 1 && adapter.counts().badStream == 1);
  CHECK(adapter.counts().badVoice == 1 && adapter.counts().badHalf == 1);
}

// With the DJ package bound (the menus' sound), the same clip streams its range of the package, also after a restart.
void aBoundPackagesClipPlays() {
  SoundAdapter adapter;
  adapter.bindClipPackage();
  adapter.restart();
  const Commands out = translate(adapter, {sim::StreamMemoryClip{2, 0x1000, 4}});
  const auto* start = at<audio::StartStream>(out, 0);
  CHECK(out.size() == 1 && start != nullptr && start->slot == 2 && isPackageClipKey(start->entry));
  CHECK(adapter.counts().memoryClips == 0);
}

// The driver's key status over a voice's life (fields-sound.md 15, r4's replies): 0 at rest, 1 keyed on and sounding, 3 keyed on over a voice that ended (a one-shot), 2 released and
// still sounding, and 0 again when the release has died away or when a voice that had ended is released.
void theReportIsTheKeyStatusOfTheDriver() {
  SoundAdapter adapter;
  Voices mixer{};
  CHECK(adapter.report(mixer).voices[0] == 0);   // never started
  translate(adapter, {fullChange(0, {1, 0}), sim::VoiceKey{0, true}, fullChange(1, {1, 0}), sim::VoiceKey{1, true}, fullChange(2, {1, 0}), sim::VoiceKey{2, true}});
  mixer[0] = audio::VoiceState::Sounding;   // on
  mixer[1] = audio::VoiceState::Off;        // its sample ended while keyed on: on and ended
  mixer[2] = audio::VoiceState::Sounding;
  translate(adapter, {sim::VoiceKey{2, false}});   // released, and its release goes on: ended only
  mixer[2] = audio::VoiceState::Releasing;
  sim::SoundReport report = adapter.report(mixer);
  CHECK(report.voices[0] == sim::kReportOn);
  CHECK(report.voices[1] == (sim::kReportOn | sim::kReportKeyDisagrees));
  CHECK(report.voices[2] == sim::kReportKeyDisagrees);
  mixer[2] = audio::VoiceState::Off;   // the release has died away: at rest again
  report = adapter.report(mixer);
  CHECK(report.voices[2] == 0);
  translate(adapter, {sim::VoiceKey{1, false}});   // a voice that had ended is released: at rest at once
  CHECK(adapter.report(mixer).voices[1] == 0);
  translate(adapter, {fullChange(2, {1, 0}), sim::VoiceKey{2, true}});   // started again
  mixer[2] = audio::VoiceState::Sounding;
  CHECK(adapter.report(mixer).voices[2] == sim::kReportOn);
  for (const std::uint8_t v : report.voices) CHECK(v <= sim::kReportMax);
}

// The levels the music voices hold, as the flush sends them: the left channel voice (47) on the left, the right channel voice (46) on the right.
sim::VoiceChange levelsOf(std::int32_t voice, std::int16_t left, std::int16_t right) {
  sim::VoiceChange c{};
  c.voice = voice;
  c.fields.left = c.fields.right = true;
  c.left = left;
  c.right = right;
  return c;
}

void aMusicStartsAtItsGoWithTheLevelsOfItsTwoVoices() {
  SoundAdapter adapter;
  Commands out = translate(adapter, {levelsOf(47, 9000, 0), levelsOf(46, 0, 8000), sim::StreamDiscStart{37, 4, false}, sim::StreamDiscPair{1}});
  CHECK(out.empty());   // paused: nothing plays until the go
  out = translate(adapter, {sim::StreamDiscRun{}});
  const auto* start = at<audio::StartStream>(out, 0);
  CHECK(out.size() == 1 && start != nullptr);
  if (start == nullptr) return;
  CHECK(start->slot == 0 && start->entry == streamKeyOfEntry(37) && start->channels == 4 && start->pair == 1);
  CHECK(start->left == 9000 && start->right == 8000);
  out = translate(adapter, {levelsOf(47, 4500, 0), sim::VoiceKey{47, true}, levelsOf(46, 0, 4000)});   // the music fade: the slot levels, the key is no command
  CHECK(out.size() == 2);
  const auto* first = at<audio::SetStreamLevel>(out, 0);
  CHECK(first != nullptr && first->slot == 0 && first->left == 4500 && first->right == 8000);
  const auto* second = at<audio::SetStreamLevel>(out, 1);
  CHECK(second != nullptr && second->left == 4500 && second->right == 4000);
  out = translate(adapter, {sim::StreamDiscPair{0}});   // a playing music switches its pair (Kamata#23)
  CHECK((out.size() == 1 && at<audio::SetStreamPair>(out, 0) != nullptr && *at<audio::SetStreamPair>(out, 0) == audio::SetStreamPair{0, 0}));
  out = translate(adapter, {sim::StreamDiscStop{}});
  CHECK(out.size() == 1 && at<audio::StopStream>(out, 0) != nullptr && at<audio::StopStream>(out, 0)->slot == 0);
  CHECK(translate(adapter, {sim::StreamDiscStop{}}).empty());   // already silent
}

void aMusicThatStartsRunningPlaysAtOnceAndLoopsWhenItEnds() {
  SoundAdapter adapter;
  Commands out = translate(adapter, {sim::StreamDiscStart{5, 2, true}});
  CHECK(out.size() == 1 && at<audio::StartStream>(out, 0) != nullptr && at<audio::StartStream>(out, 0)->entry == 5);
  Streams ended{};
  ended[0].state = audio::StreamState::Ended;
  adapter.progress(ended);
  out = translate(adapter, {});   // started again at the next tick
  CHECK(out.size() == 1 && at<audio::StartStream>(out, 0) != nullptr && at<audio::StartStream>(out, 0)->entry == 5);
  CHECK(translate(adapter, {}).empty());
}

// The music ran out in the last block and the game stops it in the tick that restarts it: the restart comes first, the stop after, so no slot plays at the end (audio-host.md 8.4).
void aMusicStopInTheTickOfItsRestartLeavesNothingPlaying() {
  SoundAdapter adapter;
  translate(adapter, {sim::StreamDiscStart{5, 2, true}});
  Streams ended{};
  ended[0].state = audio::StreamState::Ended;
  adapter.progress(ended);
  const Commands out = translate(adapter, {sim::StreamDiscStop{}});
  CHECK(out.size() == 2 && at<audio::StartStream>(out, 0) != nullptr && at<audio::StopStream>(out, 1) != nullptr);
  CHECK(translate(adapter, {}).empty());   // and it is not started again
}

void aClipPlaysOnItsSlotAtTheLevelsOfItsVoice() {
  SoundAdapter adapter;
  Commands out = translate(adapter, {levelsOf(45, 7000, 6000), sim::StreamClip{2, 11, 304}});
  const auto* start = at<audio::StartStream>(out, 0);
  CHECK(out.size() == 1 && start != nullptr);
  if (start == nullptr) return;
  CHECK(start->slot == 2 && start->entry == streamKeyOfClip(11) && start->channels == 1 && start->left == 7000 && start->right == 6000);
  out = translate(adapter, {levelsOf(45, 100, 200)});
  CHECK(out.size() == 1 && at<audio::SetStreamLevel>(out, 0) != nullptr && at<audio::SetStreamLevel>(out, 0)->slot == 2 && at<audio::SetStreamLevel>(out, 0)->right == 200);
  out = translate(adapter, {sim::StreamStop{2}});
  CHECK(out.size() == 1 && at<audio::StopStream>(out, 0) != nullptr);
  CHECK(translate(adapter, {levelsOf(45, 1, 2)}).empty());   // a stopped slot takes no level
}

void aSlotThatPlaysNothingConsumesPagesOnThePitchClock() {
  SoundAdapter adapter;
  std::uint64_t total = 0;
  for (int tick = 0; tick < 60; ++tick) {
    const sim::StreamProgress progress = adapter.progress(Streams{});
    for (const std::uint16_t pages : progress.pagesPlayed) CHECK(pages == 1 || pages == 2);   // 1.64 a tick
    total += progress.pagesPlayed[2];
    CHECK(progress.preparedMask == 0 && progress.finishedMask == 0);
  }
  CHECK(total == 98);   // 60 ticks of 800 frames at 0xEB3 of 0x1000, in pages of 448 frames
}

void aPlayingSlotGivesThePagesTheMixerPlayed() {
  SoundAdapter adapter;
  translate(adapter, {sim::StreamClip{2, 0, 10}});
  Streams playing{};
  playing[2].state = audio::StreamState::Playing;
  playing[2].blocks = 26;
  CHECK(adapter.progress(playing).pagesPlayed[2] == 1);
  playing[2].blocks = 50;   // 3 pages in all
  CHECK(adapter.progress(playing).pagesPlayed[2] == 2);
  CHECK(adapter.progress(playing).pagesPlayed[2] == 0);
  playing[2].state = audio::StreamState::Ended;   // it ran out: the slot goes on at the clock, a clip is not started again
  CHECK(adapter.progress(playing).pagesPlayed[2] <= 2);
  CHECK(translate(adapter, {}).empty());
}

// The one read of a tick gives both: the report from the voices and the pages from the slots, and a second tick reads the pages' clock on.
void theReadBackIsTheReportAndTheProgressOfOneRead() {
  SoundAdapter adapter;
  translate(adapter, {fullChange(4, {1, 0}), sim::VoiceKey{4, true}});
  Voices voices{};
  voices[4] = audio::VoiceState::Sounding;
  const SoundReadBack back = adapter.readBack(voices, Streams{});
  CHECK(back.report.voices[4] == 0 && back.report.voices[45] == sim::kReportOn);   // the first read: the driver at rest, its stream voices on
  CHECK(back.progress.pagesPlayed[2] == 1);   // the first tick of the clock
  CHECK(adapter.report(voices).voices[4] == sim::kReportOn);
  CHECK(adapter.readBack(voices, Streams{}).report.voices[4] == sim::kReportOn);   // the next tick reads what this tick's block made
}

// The first read is the driver at rest whatever the mixer says, and each later one is a block late: the report of block n comes with the read after block n + 1.
void theFirstReadIsTheDriverAtRestAndEachLaterOneIsABlockLate() {
  SoundAdapter adapter;
  translate(adapter, {fullChange(4, {1, 0}), sim::VoiceKey{4, true}});
  Voices voices{};
  voices[4] = audio::VoiceState::Sounding;
  const SoundReadBack first = adapter.readBack(voices, Streams{});
  for (std::size_t v = 0; v < audio::kVoiceCount; ++v) CHECK(first.report.voices[v] == (v >= 45 ? sim::kReportOn : 0));   // the stream voices 45 to 47 run, the rest rest
  voices[4] = audio::VoiceState::Off;   // the voice ends in the next block, while the key is held
  const SoundReadBack second = adapter.readBack(voices, Streams{});
  CHECK(second.report.voices[4] == sim::kReportOn);   // the first block's report, not the second's
  CHECK(adapter.readBack(voices, Streams{}).report.voices[4] == (sim::kReportOn | sim::kReportKeyDisagrees));   // the second block's, a read later
}

void theMusicTwoVoicesConsumeTheSamePage() {
  SoundAdapter adapter;
  translate(adapter, {sim::StreamDiscStart{5, 2, true}});
  Streams playing{};
  playing[0].state = audio::StreamState::Playing;
  playing[0].blocks = 40;
  const sim::StreamProgress progress = adapter.progress(playing);
  CHECK(progress.pagesPlayed[0] == 2 && progress.pagesPlayed[1] == 2);
}

// The driver keeps its three stream voices on (r4: 1 at every tick from the first), whatever its slot holds or the key says, so no event moves their report.
void theStreamVoicesAreOnWhateverTheirSlotsHold() {
  SoundAdapter adapter;
  Voices voices{};
  for (const std::int32_t voice : {45, 46, 47}) CHECK(adapter.report(voices).voices[static_cast<std::size_t>(voice)] == sim::kReportOn);   // nothing sent yet
  translate(adapter, {sim::StreamClip{2, 0, 10}, sim::VoiceKey{45, false}, sim::StreamDiscStart{5, 2, false}, sim::VoiceKey{47, true}});
  CHECK(adapter.report(voices).voices[45] == sim::kReportOn && adapter.report(voices).voices[46] == sim::kReportOn && adapter.report(voices).voices[47] == sim::kReportOn);
  translate(adapter, {sim::StreamStop{2}});   // the clip is over
  CHECK(adapter.report(voices).voices[45] == sim::kReportOn);
}

}  // namespace

int main() {
  aStartTakesItsFieldsAndItsReverb();
  aHalfOfTheEnvelopeKeepsTheOther();
  aChangeOfAPlayingVoiceIsAChangeAndKeepsItsBaseNote();
  aSampleSentToAPlayingVoiceIsCountedNotSent();
  aSameTickOffAndOnIsARestart();
  aKeyOffReleasesAndAKeyOnWithoutFieldsIsCounted();
  theReverbAndTheMasterKeepWhatTheyWereGiven();
  aStrayBitInTheModeWordMakesAnUnknownMode();
  theGamesSoundStartIsModeTwoAndThree();
  whatIsNotHandledIsCounted();
  aBoundPackagesClipPlays();
  aMusicStartsAtItsGoWithTheLevelsOfItsTwoVoices();
  aMusicThatStartsRunningPlaysAtOnceAndLoopsWhenItEnds();
  aMusicStopInTheTickOfItsRestartLeavesNothingPlaying();
  aClipPlaysOnItsSlotAtTheLevelsOfItsVoice();
  aSlotThatPlaysNothingConsumesPagesOnThePitchClock();
  aPlayingSlotGivesThePagesTheMixerPlayed();
  theReadBackIsTheReportAndTheProgressOfOneRead();
  theFirstReadIsTheDriverAtRestAndEachLaterOneIsABlockLate();
  theMusicTwoVoicesConsumeTheSamePage();
  theStreamVoicesAreOnWhateverTheirSlotsHold();
  theReportIsTheKeyStatusOfTheDriver();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("host_sound_adapter: all checks passed\n");
  return 0;
}
