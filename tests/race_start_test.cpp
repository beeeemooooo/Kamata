// The block of a replay that says how a race started (src/host/race_start.h, docs/formats/REPLAY.md 2.1): every field comes back as written, and a block of the wrong
// size, count, direction word or seed is refused.
#include <cstdint>
#include <cstdio>

#include <string>
#include <vector>

#include "check.h"
#include "host/race_start.h"

int g_failures = 0;

using namespace kamata;

static host::RaceStart sample() {
  host::RaceStart s;
  s.selection.mode = core::RaceMode::GrandPrix;
  s.selection.difficulty = 3;
  s.selection.classWord = 2;
  s.selection.reverse = true;
  s.selection.group = 7;
  s.selection.courseSub = 2;
  s.selection.carCount = 14;
  s.selection.playerCount = 1;
  s.selection.computerCars = 13;
  s.selection.menuClass = 2;
  s.selection.menuRound = 3;
  s.config.bestSections = {17000, 18000, 0x7FFFFFFF};
  s.selection.players[0] = {1, 2, 3, 4, 5, 6, 7, {{{8, 9, 10}, {11, 12, 13}, {14, 15, 16}, {17, 18, 19}}}};
  s.selection.players[1] = {-1, -2, -3, -4, -5, -6, -7, {{{-8, -9, -10}, {-11, -12, -13}, {-14, -15, -16}, {-17, -18, -19}}}};
  s.config.mode = core::RaceMode::GrandPrix;
  s.config.difficulty = 3;   // the same hub word as the selection's `difficulty`
  s.config.classWord = 2;
  s.config.reverse = 1;
  s.config.surfaceWord = 7;
  s.config.courseSub = 2;
  s.config.lapThreshold = 3;
  s.config.carCount = 14;
  s.config.rampWord = 9;
  s.config.rubberBandSwitch = 1;
  s.config.checkpointRace = 0;
  s.config.bestLap = -5;
  s.config.trackChoice = 4;
  s.config.libraryRandom = 0xDEADBEEFu;
  s.seed = 185;
  s.introTicks = 721;
  s.frameWordStart = 2883;
  return s;
}

static void everyFieldComesBack() {
  const auto bytes = host::encodeRaceStart(sample());
  CHECK(bytes.size() == 4 * host::kRaceStartWords);
  const auto out = host::decodeRaceStart(bytes);
  CHECK(out.ok());
  const host::RaceStart& a = out.value;
  const host::RaceStart b = sample();
  CHECK(a.selection.difficulty == 3 && a.selection.reverse && a.selection.group == 7 && a.selection.computerCars == 13);
  CHECK(a.selection.courseSub == 2 && a.selection.players[0].ownColours[3][2] == 19 && a.selection.players[1].ownColours[0][0] == -8);
  CHECK(a.selection.players[0].manual == 7 && a.selection.players[1].carClass == -1 && a.selection.players[1].manual == -7);
  CHECK(a.config.difficulty == 3 && a.config.reverse == 1 && a.config.bestLap == -5 && a.config.trackChoice == 4 && a.config.libraryRandom == b.config.libraryRandom);
  CHECK(a.selection.menuClass == 2 && a.selection.menuRound == 3 && a.config.bestSections == b.config.bestSections);
  CHECK(a.seed == 185 && a.introTicks == 721 && a.frameWordStart == 2883);
  CHECK(host::encodeRaceStart(a) == bytes);  // nothing is lost: written again, the same bytes
}

// The byte offset of a named word of the block (the encoder's own list of names), so no test counts words.
static std::size_t at(const std::string& name) {
  const std::vector<std::string> names = host::raceStartWordNames();
  for (std::size_t i = 0; i < names.size(); ++i)
    if (names[i] == name) return 4 * (1 + i);   // the count comes first
  CHECK(false);
  return 0;
}

static void aBadBlockIsRefused() {
  CHECK(host::raceStartWordNames().size() + 1 == host::kRaceStartWords);   // the list the codec walks is the block
  auto bytes = host::encodeRaceStart(sample());
  auto shorter = bytes;
  shorter.pop_back();
  CHECK(!host::decodeRaceStart(shorter).ok());
  auto count = bytes;
  count[0] = 65;   // the count of version 2's block
  CHECK(!host::decodeRaceStart(count).ok());
  auto direction = bytes;
  direction[at("selection.reverse")] = 2;
  CHECK(!host::decodeRaceStart(direction).ok());
  // The hub's course words are held twice and must agree: the selection's sub against the configuration's game state, the group against the surface word.
  auto sub = bytes;
  sub[at("selection.courseSub")] = 0;
  CHECK(!host::decodeRaceStart(sub).ok());
  auto group = bytes;
  group[at("selection.group")] = 6;
  CHECK(!host::decodeRaceStart(group).ok());
  auto both = bytes;
  both[at("selection.courseSub")] = 0;
  both[at("config.courseSub")] = 0;
  CHECK(host::decodeRaceStart(both).ok());
  // A mode word no writer of the hub produces (7, 9, a negative one, one above 9) is refused, in either copy; the copies of the mode, the direction, the class and the difficulty must agree.
  for (const std::uint8_t word : {std::uint8_t{7}, std::uint8_t{9}, std::uint8_t{200}}) {
    auto mode = bytes;
    mode[at("selection.mode")] = word;
    mode[at("config.mode")] = word;
    CHECK(!host::decodeRaceStart(mode).ok());
    auto selectionOnly = bytes;
    selectionOnly[at("selection.mode")] = word;
    CHECK(!host::decodeRaceStart(selectionOnly).ok());
  }
  auto negative = bytes;
  negative[at("selection.mode") + 3] = 0x80;
  CHECK(!host::decodeRaceStart(negative).ok());
  auto disagree = bytes;
  disagree[at("config.mode")] = 2;
  CHECK(!host::decodeRaceStart(disagree).ok());
  auto otherWay = bytes;
  otherWay[at("config.reverse")] = 0;
  CHECK(!host::decodeRaceStart(otherWay).ok());
  auto classWord = bytes;
  classWord[at("config.classWord")] = 3;
  CHECK(!host::decodeRaceStart(classWord).ok());
  auto difficulty = bytes;
  difficulty[at("config.difficulty")] = 2;
  CHECK(!host::decodeRaceStart(difficulty).ok());
  auto seed = bytes;
  seed[at("seed") + 2] = 1;  // the seed word: 0x10000 + 185
  CHECK(!host::decodeRaceStart(seed).ok());
}

// The options' volume steps (version 4): the defaults leave the block at 70 words, as it always was; other steps make it 71 and come back; a step past the tables is refused.
static void theVolumeStepsRideInTheBlock() {
  host::RaceStart s = sample();
  CHECK(s.soundSteps == core::kDefaultSoundSteps && host::encodeRaceStart(s).size() == 4 * host::kRaceStartWords);
  s.soundSteps = {4, 15, 0};
  const auto bytes = host::encodeRaceStart(s);
  CHECK(bytes.size() == 4 * host::kRaceStartWordsWithSteps);
  const auto back = host::decodeRaceStart(bytes);
  CHECK(back.ok() && back.value.soundSteps == s.soundSteps && host::encodeRaceStart(back.value) == bytes);
  auto bad = bytes;
  bad[bad.size() - 3] = 16;   // the voice's byte of the 71st word
  CHECK(!host::decodeRaceStart(bad).ok());
  auto badCount = bytes;
  badCount[0] = 70;   // a count that disagrees with the block's size
  CHECK(!host::decodeRaceStart(badCount).ok());
}

// The extra chase camera (version 5): a 72nd word, bit 0; the steps' word is written before it, the defaults' when they are. A race without it is the block it was.
void theExtraChaseCameraRidesInTheBlock() {
  host::RaceStart s;
  s.extraChaseCamera = true;
  const auto bytes = host::encodeRaceStart(s);
  CHECK(bytes.size() == 4 * host::kRaceStartWordsWithCamera);
  const auto back = host::decodeRaceStart(bytes);
  CHECK(back.ok() && back.value.extraChaseCamera && back.value.soundSteps == core::kDefaultSoundSteps && host::encodeRaceStart(back.value) == bytes);
  s.soundSteps = {4, 15, 0};
  const auto both = host::decodeRaceStart(host::encodeRaceStart(s));
  CHECK(both.ok() && both.value.extraChaseCamera && both.value.soundSteps == s.soundSteps);
  auto bad = bytes;
  bad[bad.size() - 4] = 3;   // an option bit nobody knows
  CHECK(!host::decodeRaceStart(bad).ok());
  s.extraChaseCamera = false;
  CHECK(host::encodeRaceStart(s).size() == 4 * host::kRaceStartWordsWithSteps);
}

int main() {
  theVolumeStepsRideInTheBlock();
  theExtraChaseCameraRidesInTheBlock();
  everyFieldComesBack();
  aBadBlockIsRefused();
  if (g_failures == 0) std::printf("all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
