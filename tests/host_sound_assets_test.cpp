// What the mixer plays from (src/host/sound_assets.*, docs/behaviour/audio-host.md 3): a stream the cache does not hold is not there, and, over the user's disc (the folder in
// KAMATA_DISC_FOLDER; the disc part is skipped with code 77 when it is not set), a bank is decoded, an entry with no samples and an entry that does not exist are refused naming
// the entry.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "core/race_mode.h"
#include "assets/game_files.h"
#include "check.h"
#include "host/sound_assets.h"
#include "host/sound_wants.h"
#include "sim/intro_stage.h"
#include "sim/race.h"
#include "sim/race_config.h"
#include "sim/sim_data.h"

using namespace kamata;
using namespace kamata::host;

int g_failures = 0;

namespace {

void aStreamThatWasNotCachedIsNotThere() {
  CachedStreams streams;
  CHECK(streams.open(5, 2) == nullptr);
  streams.add(6, {1, 2, 3});   // held, but not a stream of two channels: the decoder refuses it
  CHECK(streams.open(6, 2) == nullptr);
  CHECK(streams.open(5, 2) == nullptr);
}

// The cache keeps one copy of an entry, however often it is played: the feeds it opens share the bytes, and a clip and a stream have keys that never meet.
void feedsShareTheBytesAndKeysNeverMeet() {
  CachedStreams streams;
  std::vector<std::uint8_t> row(0x200, 0);   // two channels of one run of 0x100 bytes: all-zero blocks
  streams.add(streamKeyOfEntry(9), row);
  streams.add(streamKeyOfClip(0), std::vector<std::uint8_t>(0x100, 0));
  const auto first = streams.open(streamKeyOfEntry(9), 2);
  const auto second = streams.open(streamKeyOfEntry(9), 2);
  CHECK(first != nullptr && second != nullptr && first.get() != second.get());
  CHECK(streams.open(streamKeyOfClip(0), 1) != nullptr);
  CHECK(streams.open(streamKeyOfClip(9), 1) == nullptr && streams.open(streamKeyOfEntry(0), 1) == nullptr);   // clip 9 is not entry 9, and clip 0 is not entry 0
  CHECK(streamKeyOfClip(0) != streamKeyOfEntry(0) && streamKeyOfClip(1000) != streamKeyOfEntry(1000));
}

// What a race's tables name, from a table made by hand: each bank of a group once and in order (the unused records and the archive's first entry are none), the flyover's cue when the
// table of streams reaches it, every clip in its order, and nothing for a run with no sound.
void theWantsAreWhatTheTablesName() {
  sim::SoundData data;
  const sim::RaceConfig demo = [] { sim::RaceConfig c; c.mode = kamata::core::RaceMode::Demo; c.classWord = 1; return c; }();   // the music player's demo (class word 1): no music of its own (the title's demo has one since the replay's sound, PR 500)
  CHECK(soundWantsOf(data, demo).banks.empty());   // not enabled: nothing
  data.enabled = true;
  data.groups.resize(5);
  data.groups[0].sample = {0, 0};
  data.groups[1].sample = {909, 3};
  data.groups[2].sample = {12, 0};
  data.groups[3].sample = {909, 4};   // the same bank again
  data.groups[4].sample = {0, 7};
  data.clips = {{31, sim::kWholeEntry}, {40, 2}, {40, 5}};
  SoundWants wants = soundWantsOf(data, demo);
  CHECK((wants.banks == std::vector<std::uint32_t>{909, 12}));
  CHECK(wants.streams.empty());   // the table of streams does not reach the cue
  CHECK(wants.clips.size() == 3 && wants.clips[0].entry == 31 && wants.clips[0].section == kWholeClipEntry && wants.clips[1].entry == 40 && wants.clips[1].section == 2 && wants.clips[2].section == 5);
  data.streams.resize(static_cast<std::size_t>(sim::kIntroCue));
  wants = soundWantsOf(data, demo);
  CHECK((wants.streams == std::vector<std::uint32_t>{static_cast<std::uint32_t>(sim::kIntroCue - 1)}));   // stream id 0x26 is archive entry 0x25
  sim::RaceConfig titleDemo = demo;   // the title's demo (class word 0) asks for the track stream of its ramp word, id 6 + the choice
  titleDemo.classWord = 0;
  titleDemo.trackChoice = 2;
  CHECK((soundWantsOf(data, titleDemo).streams == std::vector<std::uint32_t>{static_cast<std::uint32_t>(sim::kIntroCue - 1), 7}));
  // A race below the demo's mode also wants its course's music (id 0x18 + 2 * group + direction), its track's (id 6 + the choice) and its replay's (the win's theme 0x14, and the track as the
  // replay asks for it: id 5 for no track), each once; a table that does not reach one leaves it out.
  sim::RaceConfig race;
  race.mode = kamata::core::RaceMode::GrandPrix;
  race.surfaceWord = 2;
  race.reverse = 1;
  race.trackChoice = 3;
  data.streams.resize(0x30);
  wants = soundWantsOf(data, race);
  CHECK((wants.streams == std::vector<std::uint32_t>{static_cast<std::uint32_t>(sim::kIntroCue - 1), 0x1C, 8, 0x13}));   // ids 0x1D (0x18 + 4 + 1), 9 and 0x14 are entries 0x1C, 8 and 0x13
  race.trackChoice = -1;
  data.streams.resize(0x1C);
  wants = soundWantsOf(data, race);
  CHECK((wants.streams == std::vector<std::uint32_t>{0x13, 4}));   // entry 0x1C is not in a table of 0x1C entries and there is no track; the replay's win theme and its stream 5 are
}

bool overTheDisc() {
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  if (folder == nullptr || *folder == 0) return false;
  auto game = assets::GameFiles::open(folder);
  CHECK(game.ok());
  if (!game.ok()) return true;

  const auto good = loadSoundAssets(*game.value, SoundWants{{909}, {}, {}});
  CHECK(good.ok());
  if (good.ok()) CHECK(good.value.banks.find({909, 0}) != nullptr);

  const auto missing = loadSoundAssets(*game.value, SoundWants{{909, 99999}, {}, {}});
  CHECK(!missing.ok() && missing.error.find("99999") != std::string::npos);

  const auto noSamples = loadSoundAssets(*game.value, SoundWants{{910}, {}, {}});   // a table of sounds: the header again and words
  CHECK(!noSamples.ok() && noSamples.error.find("910") != std::string::npos && noSamples.error.find("no samples") != std::string::npos);

  const auto missingStream = loadSoundAssets(*game.value, SoundWants{{}, {99999}, {}});
  CHECK(!missingStream.ok() && missingStream.error.find("sound stream 99999") != std::string::npos);

  // The announcer's clips as the loader names them (sound_clips_load.cpp): a section of the pack 0x448, and a whole entry from 0x449.
  const auto clips = loadSoundAssets(*game.value, SoundWants{{}, {37}, {{0x448, 0}, {0x449, kWholeClipEntry}}});
  CHECK(clips.ok());
  if (clips.ok()) {
    CHECK(clips.value.streams.open(streamKeyOfClip(0), 1) != nullptr && clips.value.streams.open(streamKeyOfClip(1), 1) != nullptr);
    CHECK(clips.value.streams.open(streamKeyOfEntry(37), 2) != nullptr && clips.value.streams.open(streamKeyOfClip(2), 1) == nullptr);
  }
  const auto noSection = loadSoundAssets(*game.value, SoundWants{{}, {}, {{0x448, 9999}}});
  CHECK(!noSection.ok() && noSection.error.find("sound clip 0") != std::string::npos && noSection.error.find("9999") != std::string::npos);
  return true;
}

}  // namespace

int main() {
  aStreamThatWasNotCachedIsNotThere();
  feedsShareTheBytesAndKeysNeverMeet();
  theWantsAreWhatTheTablesName();
  const bool disc = overTheDisc();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("host_sound_assets: all checks passed%s\n", disc ? "" : " (the disc part was skipped)");
  return disc ? 0 : 77;
}
