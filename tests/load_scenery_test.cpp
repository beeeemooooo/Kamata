// The scenery data loader (src/load/scenery_data_load.h) over a made-up executable (the table of events, the words of the data section) and a made-up pack: what it makes of them and each of its refusals. No byte
// of the game is in it; the real course data goes through the loader in scenery_disc_test.cpp.
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/release.h"
#include "check.h"
#include "load/scenery_data_load.h"
#include "load_test_support.h"
#include "scenery_test_support.h"

using namespace kamata;
using namespace kamata::scenery_test;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000, kGlobalPointer = kProgram + 0x800, kTable = kProgram + 0x40, kAngle = kProgram + 0x900, kLampWords = kProgram + 0xA00, kBeaconWords = kProgram + 0xB00;
constexpr float kPi = 3.1415927f, kTwoPi = 6.2831855f;
constexpr std::uint32_t kSoundWordsBelow = 0x100;   // the positional sound's twelve factors: gp - 0x100 down to gp - 0xD4, the k-th worth 1000 + k

// What a test changes about the made-up game.
struct Scenario {
  std::vector<std::array<int, 15>> events;
  std::vector<int> helicopterParents = {-1, 0, 0};   // skeleton entry 0x14
  std::vector<int> birdTranslated = {1, 0, 0, 0, 0}; // skeleton entry 0x18's flags: the bird has five parts, so five bones
  unsigned beatBones = 5;                            // the bones of the wing-beat tracks
  unsigned translationTriples = 1;                   // the triples a frame of the animation's translation track holds
  float secondHalfTurn = kPi;                        // one of the copies of pi
  bool angleInFile = true;
};

assets::ReleaseInfo release() {
  assets::ReleaseInfo info;
  info.loader.globalPointer = kGlobalPointer;
  info.scenery.eventTables[2] = {kTable, kTable + 0x400, kTable + 0x500, kTable + 0x600};
  info.scenery.eventTables[3] = info.scenery.eventTables[2];   // a course group with the beacon
  info.scenery.lampWords = kLampWords;
  info.scenery.beaconStep = kBeaconWords;
  info.scenery.beaconHalfTurn = kBeaconWords + 4;
  info.scenery.beaconX = kBeaconWords + 8;
  info.scenery.beaconZ = kBeaconWords + 12;
  info.scenery.beaconFullTurn = kBeaconWords + 16;
  info.scenery.beaconArm = kBeaconWords + 20;
  info.scenery.beaconFacing = kBeaconWords + 24;
  info.scenery.beaconColour = kBeaconWords + 28;
  info.scenery.sharedAngle = kAngle;
  info.scenery.rotorStep = 4;
  info.scenery.downStep = 8;
  info.scenery.upStep = 12;
  info.scenery.negativeHalfTurn = 16;
  info.scenery.halfTurn = {20, 24, 28, 32, 36};
  info.scenery.fullTurn = {40, 44, 48, 52, 56, 60, 64};
  info.scenery.soundWords = kSoundWordsBelow;
  return info;
}

void putFloat(std::vector<std::uint8_t>& bytes, std::uint32_t address, float value) { load_test::put(bytes, address - kProgram, std::bit_cast<std::uint32_t>(value), 4); }

assets::ExecutableImage makeImage(const Scenario& s) {
  std::vector<std::uint8_t> bytes(0x1000, 0);
  load_test::put(bytes, kTable - kProgram, s.events.size(), 2);
  for (std::size_t n = 0; n < s.events.size(); ++n)
    for (std::size_t w = 0; w < 15; ++w) load_test::put(bytes, kTable - kProgram + 2 + 30 * n + 2 * w, static_cast<std::uint16_t>(s.events[n][w]), 2);
  putFloat(bytes, kGlobalPointer - 4, 0.62831855f);
  putFloat(bytes, kGlobalPointer - 8, 0.015707964f);
  putFloat(bytes, kGlobalPointer - 12, 0.10471976f);
  putFloat(bytes, kGlobalPointer - 16, -kPi);
  for (const std::uint32_t below : {20u, 24u, 28u, 32u, 36u}) putFloat(bytes, kGlobalPointer - below, below == 24 ? s.secondHalfTurn : kPi);
  for (const std::uint32_t below : {40u, 44u, 48u, 52u, 56u, 60u, 64u}) putFloat(bytes, kGlobalPointer - below, kTwoPi);
  putFloat(bytes, kAngle, 1.5f);
  for (std::uint32_t k = 0; k < 12; ++k) putFloat(bytes, kGlobalPointer - kSoundWordsBelow + 4 * k, 1000.0f + static_cast<float>(k));
  for (std::uint32_t i = 0; i < sim::kSceneryLampWordCount; ++i) putFloat(bytes, kLampWords + 4 * i, 100.0f + static_cast<float>(i));
  for (std::uint32_t i = 0; i < 7; ++i) putFloat(bytes, kBeaconWords + 4 * i, 200.0f + static_cast<float>(i));
  for (std::uint32_t i = 0; i < 4; ++i) load_test::put(bytes, kBeaconWords + 28 + 4 * i - kProgram, std::array<std::uint32_t, 4>{0x40, 0xA0, 0xC0, 0x80}[i], 4);   // the colour record's four words
  auto image = assets::ExecutableImage::parse(load_test::makeElf({{kProgram, s.angleInFile ? bytes : std::vector<std::uint8_t>(bytes.begin(), bytes.begin() + 0x880)}}));
  CHECK(image.ok());
  return std::move(image.value);
}

Bytes makePack(const Scenario& s) {
  std::vector<Bytes> entries(0x60);
  const auto rest = [](unsigned bones) { return restPose(std::vector<std::array<float, 4>>(bones, {1.0f, 2.0f, 3.0f, 1.0f})); };
  std::vector<int> helicopterFlags(s.helicopterParents.size(), 0);
  helicopterFlags[0] = 1;   // the body takes the animation's one triple
  entries[0x14] = hierarchy(s.helicopterParents, helicopterFlags);
  entries[0x15] = rest(static_cast<unsigned>(s.helicopterParents.size()));
  std::vector<int> birdParents(s.birdTranslated.size(), 0);
  birdParents[0] = -1;
  entries[0x18] = hierarchy(birdParents, s.birdTranslated);
  entries[0x19] = rest(static_cast<unsigned>(s.birdTranslated.size()));
  entries[0x1A] = hierarchy({-1}, {1});
  entries[0x1B] = rest(1);
  const std::vector<std::uint16_t> beat(3 * s.beatBones, 7);
  entries[0x50] = rotationTrack(s.beatBones, 1, beat);
  entries[0x52] = rotationTrack(s.beatBones, 1, beat);
  entries[0x60 - 2] = rotationTrack(2, 2, std::vector<std::uint16_t>(12, 5));   // the animation's rotation track (entry 0x5E) ...
  entries[0x60 - 1] = translationTrack(s.translationTriples, 2, {0, 0, 0}, 1.0f, std::vector<std::int16_t>(6 * s.translationTriples, 3));   // ... and its translation track
  return pack(entries);
}

constexpr int kAnimation = 0x5E;
// Words: courses, nodes 0 to 7, type, animation, light nodes 0 to 2, ranged.
std::array<int, 15> event(int type, bool ranged, int light = 100, int animation = kAnimation) {
  return {0x0FFF, 10, 20, -1, -1, -1, -1, -1, -1, type, animation, light, light, light, ranged ? 1 : 0};
}

core::Outcome<sim::SceneryData> loadWith(const Scenario& s, std::uint32_t lightNodes = 200, std::uint32_t group = 2, std::uint32_t sub = 0) {
  const Bytes bytes = makePack(s);
  return load::loadSceneryData(release(), makeImage(s), bytes, {group, sub, false, false, lightNodes});
}

void makesTheRecords() {
  Scenario s;
  s.events = {event(0, false), event(2, true), event(5, false), event(5, true)};   // a helicopter, a bird, two of one animation
  const auto made = loadWith(s);
  CHECK(made.ok());
  if (!made.ok()) {
    std::printf("%s\n", made.error.c_str());
    return;
  }
  const sim::SceneryData& d = made.value;
  CHECK(d.events.size() == 4 && d.events[1].ranged && d.events[1].type == 2 && d.events[0].nodes[0] == 10 && d.events[0].lightNodes[2] == 100);
  CHECK(d.animations.size() == 1 && d.events[0].animation == 0 && d.events[3].animation == 0);   // each animation once
  CHECK(d.animations[0].rotation.frames == 2 && d.animations[0].translation.triples == 1);
  // Only the skeletons of the events' types are read: the helicopter's, the bird's and the traffic's.
  CHECK(d.skeletons[0].bones.size() == 3 && d.skeletons[2].bones.size() == 5 && d.skeletons[3].bones.size() == 1 && d.skeletons[1].bones.empty() && d.skeletons[4].bones.empty());
  CHECK(d.skeletons[0].bones[1].parent == 0 && d.skeletons[2].bones[0].translated && !d.skeletons[2].bones[1].translated && d.skeletons[0].bones[2].rest.y == 2.0f);
  CHECK(d.wingBeats[0].accent.bones == 5 && d.wingBeats[0].plain.frames == 1 && d.wingBeats[1].accent.words.empty());   // only the set a bird of the table takes
  CHECK(d.constants.halfTurn == kPi && d.constants.fullTurn == kTwoPi && d.constants.rotorStep == 0.62831855f && d.constants.downStep == 0.015707964f && d.constants.upStep == 0.10471976f);
  CHECK(d.angleStart == 1.5f);
  // The positional sound's factors, in the code's order (scenery-objects.md 7.2): each word's volume factor and then its pitch factor, words 1 and 4 taking the code's 1.0 and no word, then the second voice's two.
  CHECK((d.sound.volumeScale == std::array<float, 6>{1000.0f, 1002.0f, 1003.0f, 1005.0f, 1007.0f, 1008.0f}));
  CHECK((d.sound.pitchRatio == std::array<float, 6>{1001.0f, 1.0f, 1004.0f, 1006.0f, 1.0f, 1009.0f}));
  CHECK(d.sound.secondStartScale == 1010.0f && d.sound.secondFollowScale == 1011.0f);
  // The lamps' words are the executable's, read in the order of `SceneryLampWord`: the helicopter's first lamp is where the first word says, the aeroplane's x is the ninth.
  CHECK(d.lamps[0].count == 5 && d.lamps[0].lamps[0].place[0] == 100.0f && d.lamps[1].lamps[0].place[0] == 108.0f && d.lamps[0x12].lamps[1].place[0] == 114.0f && d.lamps[2].count == 0);
  CHECK(!d.beacon.present);   // group 2 has no beacon
  // The beacon is the course's (groups 0, 1, 3 and 5 on sub 2) and its words are the executable's.
  const auto night = loadWith(s, 200, 3, 2);
  CHECK(night.ok() && night.value.beacon.present && night.value.beacon.step == 200.0f && night.value.beacon.halfTurn == 201.0f && night.value.beacon.x == 202.0f && night.value.beacon.z == 203.0f);
  CHECK(night.ok() && night.value.beacon.fullTurn == 204.0f && night.value.beacon.arm == 205.0f && night.value.beacon.facing == 206.0f);
  CHECK(night.ok() && (night.value.beacon.colour == std::array<std::uint8_t, 4>{0x40, 0xA0, 0xC0, 0x80}));
  const auto evening = loadWith(s, 200, 3, 1);
  CHECK(evening.ok() && !evening.value.beacon.present);
  // A course with no events is an empty record, and needs no pack.
  Scenario none;
  const auto empty = load::loadSceneryData(release(), makeImage(none), {}, {2, 0, false, false, 0});
  CHECK(empty.ok() && empty.value.empty());
}

void refuses() {
  Scenario s;
  s.events = {event(5, false)};
  CHECK(loadWith(s).ok());
  Scenario noStart = s;
  noStart.events = {event(0xE, false)};   // a type the game's start function has no case for
  CHECK(!loadWith(noStart).ok());
  Scenario lowRotors = s;
  lowRotors.events = {event(0, false)};
  lowRotors.helicopterParents = {-1, 0};   // the rotors turn bones 1 and 2
  CHECK(!loadWith(lowRotors).ok());
  Scenario shortBeat = s;
  shortBeat.events = {event(2, true)};
  shortBeat.beatBones = 4;                 // a bird of 5 bones takes triples 1 to 4 of the beat
  CHECK(!loadWith(shortBeat).ok());
  Scenario fewTriples = s;
  fewTriples.events = {event(2, true)};
  fewTriples.birdTranslated = {1, 1, 1, 0, 0};   // three bones take triples and the track holds one
  CHECK(!loadWith(fewTriples).ok());
  Scenario fewBones = s;
  fewBones.events = {event(2, true)};
  fewBones.birdTranslated = {1, 0, 0};     // a bird has five parts, each drawn with the bone of its number: three bones cannot
  const auto few = loadWith(fewBones);
  CHECK(!few.ok() && few.error.find("parts") != std::string::npos);
  Scenario oneBone = s;                    // a skeleton of one bone draws every part with it: the traffic's types
  oneBone.events = {event(4, false)};      // three parts on the one-bone skeleton the types 3 to 13 share
  CHECK(loadWith(oneBone).ok());
  Scenario noAnimation = s;
  noAnimation.events = {event(5, false, 100, -3)};
  CHECK(!loadWith(noAnimation).ok());
  Scenario outside = s;
  outside.events = {event(5, false, 100, 0x70)};   // an entry past the pack's count
  CHECK(!loadWith(outside).ok());
  Scenario unequal = s;
  unequal.secondHalfTurn = 3.14f;          // the game's copies of pi must agree
  CHECK(!loadWith(unequal).ok());
  Scenario noAngle = s;
  noAngle.angleInFile = false;             // the shared angle's start is past the file's bytes
  CHECK(!loadWith(noAngle).ok());
  // The light nodes the event names lie in the course's light, for the course it exists on.
  CHECK(!loadWith(s, 100).ok());
  CHECK(loadWith(s, 101).ok());
  Scenario otherCourse = s;
  otherCourse.events[0][0] = 0x0F0F;      // exists on courses 0 and 2 only: no light check for course 1
  const Bytes bytes = makePack(otherCourse);
  CHECK(load::loadSceneryData(release(), makeImage(otherCourse), bytes, {2, 1, false, false, 5}).ok());
  CHECK(!load::loadSceneryData(release(), makeImage(otherCourse), bytes, {2, 0, false, false, 5}).ok());
  CHECK(!load::loadSceneryData(release(), makeImage(otherCourse), bytes, {7, 0, false, false, 200}).ok());   // a group the release lacks
  // A release with no room for the sound's twelve factors below the global pointer (an offset of 0 would wrap).
  assets::ReleaseInfo noSound = release();
  noSound.scenery.soundWords = 0;
  const Bytes plain = makePack(s);
  const auto refused = load::loadSceneryData(noSound, makeImage(s), plain, {2, 0, false, false, 200});
  CHECK(!refused.ok() && refused.error.find("positional sound") != std::string::npos);
}

// What the renderer's assets are asked for (`sceneryTypeRequests`): the types the table names, each once, ascending, with the rows of the game's type table; a type with no start is refused.
void asksForTheTypesOfTheTable() {
  Scenario s;
  s.events = {event(5, true), event(0, false), event(5, false), event(2, true), event(0x13, false)};
  const auto requests = load::sceneryTypeRequests(release(), makeImage(s), 2, false, false);
  CHECK(requests.ok());
  if (!requests.ok()) return;
  CHECK(requests.value.size() == 4 && requests.value[0].type == 0 && requests.value[1].type == 2 && requests.value[2].type == 5 && requests.value[3].type == 0x13);
  CHECK(requests.value[0].firstPart == 0 && requests.value[0].parts == 3 && requests.value[0].textureEntry == 1 && requests.value[0].environment);        // the helicopter: three parts, chain 1, the environment pass
  CHECK(requests.value[1].firstPart == 0xB && requests.value[1].parts == 5 && requests.value[1].textureEntry == 3 && !requests.value[1].environment);    // a bird has none
  CHECK(requests.value[2].firstPart == 0x14 && requests.value[2].parts == 1 && requests.value[2].textureEntry == 6);
  CHECK(requests.value[3].firstPart == 0x47 && requests.value[3].parts == 4 && requests.value[3].textureEntry == 0x13);
  Scenario noStart;
  noStart.events = {event(0xE, false)};
  const auto refused = load::sceneryTypeRequests(release(), makeImage(noStart), 2, false, false);
  CHECK(!refused.ok() && refused.error.find("no case") != std::string::npos);
  Scenario none;
  const auto empty = load::sceneryTypeRequests(release(), makeImage(none), 2, false, false);
  CHECK(empty.ok() && empty.value.empty());
}

}  // namespace

int main() {
  makesTheRecords();
  asksForTheTypesOfTheTable();
  refuses();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("ok\n");
  return 0;
}
