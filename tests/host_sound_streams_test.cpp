// The streams' half of the adapter alone (src/host/sound_streams.*, docs/behaviour/audio-host.md 8): the voices that are streams, the slots a clip and the music play in, the levels they take
// from the voices, the music's go, pair, loop and stop, the report and the pages. Made-up events and states: no mixer, no disc.
#include <array>
#include <cstdint>
#include <cstdio>
#include <variant>
#include <vector>

#include "audio/command.h"
#include "check.h"
#include "host/sound_streams.h"
#include "host/stream_keys.h"

using namespace kamata;
using namespace kamata::host;

int g_failures = 0;

namespace {

using Commands = SoundStreams::Commands;
using Streams = std::array<audio::StreamStatus, audio::kStreamSlotCount>;

constexpr std::int32_t kMusicLeftVoice = 47, kMusicRightVoice = 46, kClipVoice = 45;
constexpr std::uint32_t kMusicSlot = 0, kClipSlot = 2;

template <typename T>
const T* at(const Commands& commands, std::size_t i) {
  return i < commands.size() ? std::get_if<T>(&commands[i]) : nullptr;
}

sim::VoiceChange levelsOf(std::int32_t voice, std::int16_t left, std::int16_t right) {
  sim::VoiceChange c{};
  c.voice = voice;
  c.fields.left = c.fields.right = true;
  c.left = left;
  c.right = right;
  return c;
}

// Whether the commands leave the slot playing: the last start or stop of it decides.
bool playsAfter(const Commands& commands, std::uint32_t slot) {
  bool plays = false;
  for (const audio::Command& command : commands) {
    if (const auto* start = std::get_if<audio::StartStream>(&command); start != nullptr && start->slot == slot) plays = true;
    if (const auto* stop = std::get_if<audio::StopStream>(&command); stop != nullptr && stop->slot == slot) plays = false;
  }
  return plays;
}

void theStreamVoicesAreTheLastThree() {
  CHECK(!SoundStreams::isStreamVoice(44) && SoundStreams::isStreamVoice(45) && SoundStreams::isStreamVoice(46) && SoundStreams::isStreamVoice(47) && !SoundStreams::isStreamVoice(48));
  CHECK(!SoundStreams::isStreamVoice(0) && !SoundStreams::isStreamVoice(-1));
}

void aClipTakesTheLevelsAndTheReverbOfItsVoice() {
  SoundStreams streams;
  Commands out;
  streams.apply(sim::VoiceReverb{kClipVoice, true});
  streams.apply(levelsOf(kClipVoice, 7000, 6000), out);
  CHECK(out.empty());   // nothing plays: a level of a slot that does not play is only remembered
  streams.apply(sim::StreamClip{kClipSlot, 11, 304}, out);
  const auto* start = at<audio::StartStream>(out, 0);
  CHECK(out.size() == 1 && start != nullptr);
  if (start == nullptr) return;
  CHECK(start->slot == kClipSlot && start->entry == streamKeyOfClip(11) && start->channels == 1 && start->left == 7000 && start->right == 6000 && start->reverbSend);
  out.clear();
  streams.apply(levelsOf(kClipVoice, 100, 200), out);
  const auto* level = at<audio::SetStreamLevel>(out, 0);
  CHECK(out.size() == 1 && level != nullptr && level->slot == kClipSlot && level->left == 100 && level->right == 200);
  out.clear();
  streams.apply(sim::StreamStop{kClipSlot}, out);
  CHECK(out.size() == 1 && at<audio::StopStream>(out, 0) != nullptr);
  out.clear();
  streams.apply(sim::StreamStop{kClipSlot}, out);
  streams.apply(levelsOf(kClipVoice, 1, 2), out);
  CHECK(out.empty());   // already stopped: no stop, and no level
}

void theMusicTakesItsLeftFromOneVoiceAndItsRightFromTheOther() {
  SoundStreams streams;
  Commands out;
  streams.apply(levelsOf(kMusicLeftVoice, 9000, 111), out);
  streams.apply(levelsOf(kMusicRightVoice, 222, 8000), out);
  streams.apply(sim::StreamDiscStart{37, 4, false}, out);
  streams.apply(sim::StreamDiscPair{1}, out);
  CHECK(out.empty());   // paused: nothing plays until the go
  streams.apply(sim::StreamDiscRun{}, out);
  const auto* start = at<audio::StartStream>(out, 0);
  CHECK(out.size() == 1 && start != nullptr);
  if (start == nullptr) return;
  CHECK(start->slot == kMusicSlot && start->entry == streamKeyOfEntry(37) && start->channels == 4 && start->pair == 1 && start->left == 9000 && start->right == 8000);
  out.clear();
  streams.apply(levelsOf(kMusicRightVoice, 0, 4000), out);   // the fade of one voice: the slot's levels with the other's kept
  const auto* level = at<audio::SetStreamLevel>(out, 0);
  CHECK(out.size() == 1 && level != nullptr && level->slot == kMusicSlot && level->left == 9000 && level->right == 4000);
}

// Kamata#23: the status report's car loop and its engine loop are the two pairs of one four-channel music; the game switches the playing music to the second (`0x2A12F0`). The slot is told to switch, and a
// restart of the music after it ran out keeps the pair it was switched to.
void aPairForAPlayingMusicSwitchesIt() {
  SoundStreams streams;
  Commands out;
  streams.apply(sim::StreamDiscStart{5, 4, true}, out);
  CHECK(at<audio::StartStream>(out, 0) != nullptr && at<audio::StartStream>(out, 0)->pair == 0);
  out.clear();
  streams.apply(sim::StreamDiscPair{1}, out);
  CHECK((out.size() == 1 && at<audio::SetStreamPair>(out, 0) != nullptr && *at<audio::SetStreamPair>(out, 0) == audio::SetStreamPair{kMusicSlot, 1}));
  Streams ended{};
  ended[kMusicSlot].state = audio::StreamState::Ended;
  streams.progress(ended);
  out.clear();
  streams.beginTick(out);
  CHECK(out.size() == 1 && at<audio::StartStream>(out, 0) != nullptr && at<audio::StartStream>(out, 0)->pair == 1);
}

void aClipInTheGamesMemoryIsCountedAndSilencesItsSlot() {
  SoundStreams streams;
  Commands out;
  streams.apply(sim::StreamClip{kClipSlot, 0, 10}, out);
  out.clear();
  streams.apply(sim::StreamMemoryClip{kClipSlot, 0x1000, 4}, out);   // no package is bound (a race's sound): numbers that fit a package clip are not one
  CHECK(streams.counts().memoryClips == 1 && out.size() == 1 && at<audio::StopStream>(out, 0) != nullptr);
}

// The music player's DJ clips (MenuSound binds the package and names them by their place in it): the slot plays that range of the package, one channel, at its voice's levels; numbers that fit no package
// clip are counted as before.
void aPackageClipPlaysItsRangeOfThePackage() {
  SoundStreams streams;
  streams.bindPackage();
  Commands out;
  streams.apply(sim::StreamMemoryClip{kClipSlot, 0x1010, 4}, out);   // not a place of the package's (a multiple of 0x20)
  CHECK(streams.counts().memoryClips == 1 && out.empty());
  streams.apply(sim::StreamMemoryClip{kClipSlot, 0xD120, 25}, out);   // the disc's clip 1
  const auto* start = at<audio::StartStream>(out, 0);
  CHECK(out.size() == 1 && start != nullptr && start->slot == kClipSlot && start->channels == 1);
  CHECK(start != nullptr && isPackageClipKey(start->entry) && packageClipPlace(start->entry) == 0xD120 && packageClipBytes(start->entry) == 25 * 0x800);
  CHECK(streams.counts().memoryClips == 1);
  CHECK(!isPackageClipKey(streamKeyOfEntry(1134)) && !isPackageClipKey(streamKeyOfClip(0)) && isPackageClipKey(streamKeyOfPackageClip(0x7FFFFE0, 255)));
  CHECK(!packageClipFits(0x100, 0) && !packageClipFits(0x100, 256) && !packageClipFits(0x8000000, 1) && packageClipFits(0, 1));
}

void aSlotPastTheThirdIsCounted() {
  SoundStreams streams;
  Commands out;
  streams.apply(sim::StreamClip{3, 0, 1}, out);
  streams.apply(sim::StreamStop{3}, out);
  streams.apply(sim::StreamMemoryClip{9, 0, 1}, out);
  CHECK(out.empty() && streams.counts().badStream == 3 && streams.counts().memoryClips == 1);
}

void aClipOnTheMusicsSlotEndsTheMusic() {
  SoundStreams streams;
  Commands out;
  streams.apply(sim::StreamDiscStart{5, 2, true}, out);
  streams.apply(sim::StreamClip{kMusicSlot, 3, 10}, out);
  out.clear();
  streams.apply(sim::StreamDiscPair{1}, out);
  CHECK(out.empty());   // the music is no longer the slot's: nothing to switch
  Streams ended{};
  ended[kMusicSlot].state = audio::StreamState::Ended;
  streams.progress(ended);
  out.clear();
  streams.beginTick(out);
  CHECK(out.empty());   // a clip that is over is not started again
}

void aMusicThatRanOutStartsAgainAtTheNextTick() {
  SoundStreams streams;
  Commands out;
  streams.apply(sim::StreamDiscStart{5, 2, true}, out);
  Streams ended{};
  ended[kMusicSlot].state = audio::StreamState::Ended;
  streams.progress(ended);
  out.clear();
  streams.beginTick(out);
  CHECK(out.size() == 1 && at<audio::StartStream>(out, 0) != nullptr && at<audio::StartStream>(out, 0)->entry == streamKeyOfEntry(5));
  out.clear();
  streams.beginTick(out);
  CHECK(out.empty());
}

// The restart and a stop in one tick: the restart is made first (the tick begins with it), the stop is the tick's own event and comes after, so the slot is silent at the end (audio-host.md 8.4).
void aStopInTheTickOfTheMusicsRestartWins() {
  SoundStreams streams;
  Commands out;
  streams.apply(sim::StreamDiscStart{5, 2, true}, out);
  Streams ended{};
  ended[kMusicSlot].state = audio::StreamState::Ended;
  streams.progress(ended);   // it ran out: the restart waits for the next tick
  out.clear();
  streams.beginTick(out);
  streams.apply(sim::StreamDiscStop{}, out);
  CHECK(out.size() == 2 && at<audio::StartStream>(out, 0) != nullptr && at<audio::StopStream>(out, 1) != nullptr);
  CHECK(!playsAfter(out, kMusicSlot));
  Streams silent{};
  streams.progress(silent);
  out.clear();
  streams.beginTick(out);
  CHECK(out.empty());   // the music was forgotten: no restart follows
}

void aStartInTheTickOfAStopKeepsTheOrderOfTheEvents() {
  SoundStreams streams;
  Commands out;
  streams.apply(sim::StreamDiscStart{5, 2, true}, out);
  streams.apply(sim::StreamDiscStop{}, out);
  streams.apply(sim::StreamDiscStart{6, 2, true}, out);
  CHECK(playsAfter(out, kMusicSlot) && at<audio::StartStream>(out, 2) != nullptr && at<audio::StartStream>(out, 2)->entry == streamKeyOfEntry(6));
}

void aSlotThatPlaysNothingConsumesPagesOnThePitchClock() {
  SoundStreams streams;
  std::uint64_t total = 0;
  for (int tick = 0; tick < 60; ++tick) {
    const sim::StreamProgress progress = streams.progress(Streams{});
    for (const std::uint16_t pages : progress.pagesPlayed) CHECK(pages == 1 || pages == 2);   // 1.64 a tick
    total += progress.pagesPlayed[kClipSlot];
    CHECK(progress.preparedMask == 0 && progress.finishedMask == 0);
  }
  CHECK(total == 98);   // 60 ticks of 800 frames at 0xEB3 of 0x1000, in pages of 448 frames
}

void aPlayingSlotGivesThePagesTheMixerPlayedAndTheMusicsVoicesShareThem() {
  SoundStreams streams;
  Commands out;
  streams.apply(sim::StreamClip{kClipSlot, 0, 10}, out);
  Streams playing{};
  playing[kClipSlot].state = audio::StreamState::Playing;
  playing[kClipSlot].blocks = 26;
  CHECK(streams.progress(playing).pagesPlayed[kClipSlot] == 1);
  playing[kClipSlot].blocks = 50;   // 3 pages in all
  CHECK(streams.progress(playing).pagesPlayed[kClipSlot] == 2);
  CHECK(streams.progress(playing).pagesPlayed[kClipSlot] == 0);

  SoundStreams music;
  music.apply(sim::StreamDiscStart{5, 2, true}, out);
  Streams musicPlaying{};
  musicPlaying[kMusicSlot].state = audio::StreamState::Playing;
  musicPlaying[kMusicSlot].blocks = 40;
  const sim::StreamProgress progress = music.progress(musicPlaying);
  CHECK(progress.pagesPlayed[0] == 2 && progress.pagesPlayed[1] == 2);
}

// The driver's stream voices are on whatever their slots hold (fields-sound.md 15): one word, no memory.
void aStreamVoiceIsAlwaysOn() { CHECK(SoundStreams::report() == sim::kReportOn); }

}  // namespace

int main() {
  theStreamVoicesAreTheLastThree();
  aClipTakesTheLevelsAndTheReverbOfItsVoice();
  theMusicTakesItsLeftFromOneVoiceAndItsRightFromTheOther();
  aPairForAPlayingMusicSwitchesIt();
  aClipInTheGamesMemoryIsCountedAndSilencesItsSlot();
  aPackageClipPlaysItsRangeOfThePackage();
  aSlotPastTheThirdIsCounted();
  aClipOnTheMusicsSlotEndsTheMusic();
  aMusicThatRanOutStartsAgainAtTheNextTick();
  aStopInTheTickOfTheMusicsRestartWins();
  aStartInTheTickOfAStopKeepsTheOrderOfTheEvents();
  aSlotThatPlaysNothingConsumesPagesOnThePitchClock();
  aPlayingSlotGivesThePagesTheMixerPlayedAndTheMusicsVoicesShareThem();
  aStreamVoiceIsAlwaysOn();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("host_sound_streams: all checks passed\n");
  return 0;
}
