// The scenery's positional sound (src/sim/scenery_sound.h, scenery_sound_stage.h; docs/behaviour/scenery-objects.md 7). Over in-memory sound tables: the modes and the listener that silence it, the start of
// a word's voice (its group, handle, flag and the fade cleared; word 0's second voice; word 2's slide), word 4, word 5's odds, the jump that leaves a playing voice alone, word 3's slide, and the stop's fade
// marks. Over a state: the stage's binding (no sound without a table or constants, the listener's flag, the mode). Hand-made values; the game's own numbers are read by the loader (load_scenery_unit) and the
// r4 trace is compared with the oracle's (BASELINES "Course-object sounds").
#include <array>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "check.h"
#include "core/library_random.h"
#include "sim/scenery_input.h"
#include "sim/scenery_sound.h"
#include "sim/scenery_sound_stage.h"
#include "sim/sound_tables.h"
#include "sim/state_sound_tables.h"

using namespace kamata;
using namespace kamata::sim;

int g_failures = 0;

namespace {

// The records the kernels ask for, held by value (as sound_stage_test.cpp's).
struct Tables {
  std::array<SoundVoice, kVoiceCount> voices{};
  std::array<VoiceStateWord, kVoiceCount> stateWords{};
  std::array<SoundRamp, 8> ramps{};
  std::array<SoundGroup, 8> groups{};
  StreamState streamState{};
  std::array<RequestSlot, 8> slots{};
  std::array<SoundEntry, 32> entries{};
  std::map<HandleRef, SoundHandle> handles;
  SoundGlobals state{};
  std::array<SoundReverb, 2> reverbs{};
  SoundCommon commonRecord{};
  static constexpr HandleRef kGameHandle = 0x500;

  SoundVoice& voice(std::int32_t n) { return voices[static_cast<std::size_t>(n)]; }
  VoiceStateWord& stateWord(std::int32_t n) { return stateWords[static_cast<std::size_t>(n)]; }
  SoundRamp& ramp(std::int32_t n) { return ramps[static_cast<std::size_t>(n)]; }
  const SoundGroup& group(std::int32_t n) { return groups[static_cast<std::size_t>(n) % groups.size()]; }
  StreamState& streams() { return streamState; }
  RequestSlot& requestSlot(std::int32_t n) { return slots[static_cast<std::size_t>(n)]; }
  const SoundEntry& entry(std::int32_t id) { return entries[static_cast<std::size_t>(id - kSoundTableFirstId)]; }
  SoundHandle& handle(HandleRef ref) { return handles[ref]; }
  SoundGlobals& globals() { return state; }
  SoundReverb& reverb(std::int32_t half) { return reverbs[static_cast<std::size_t>(half)]; }
  SoundCommon& common() { return commonRecord; }
  HandleRef gameHandle() const { return kGameHandle; }
  SlotRef slotRef(std::int32_t n) const { return 0x1000u + 0x100u * static_cast<std::uint32_t>(n); }
  RequestSlot& slotAt(SlotRef ref) { return slots[(ref - 0x1000u) / 0x100u]; }
};
static_assert(SoundTables<Tables>);

struct Start {
  std::int32_t group, flag;
  HandleRef handle;
};

constexpr float kTwoPi = 6.2831855f, kPi = 3.1415927f;

// Plausible hearing constants (the game's values where the docs name them).
CarSoundData carsData() {
  CarSoundData cars;
  cars.loaded = 1;
  HearingConstants& h = cars.hearing;
  h.heading = {kTwoPi, kTwoPi, kTwoPi};
  h.panWrapUp = h.panLimit = h.panTurn = kTwoPi;
  h.deltaLimit = kPi;
  h.elevationLimit = kPi, h.elevationWrapDown = kTwoPi, h.elevationFloor = -kPi, h.elevationWrapUp = kTwoPi;
  h.listenerSpeedCap = h.sourceSpeedCap = 339.0f;
  h.lowerFactor = h.higherFactor = 256.0f / 9.0f;
  cars.volumeCap = 1.0f;
  return cars;
}

ScenerySoundFactors factors() {
  ScenerySoundFactors f;
  f.volumeScale = {0.35f, 0.4f, 0.013f, 0.013f, 0.2f, 0.08f};
  f.pitchRatio = {0.7f, 1.0f, 0.2f, 0.2f, 1.0f, 0.3f};
  f.secondStartScale = f.secondFollowScale = 0.1f;
  return f;
}

struct Fixture {
  Tables tables;
  ScenerySoundMemory memory;
  CarSoundData cars = carsData();
  ScenerySoundFactors scales = factors();
  std::int8_t soundMode = 0;
  bool listenerOn = true;
  core::LibraryRandomStream sceneryRandom{12345};
  core::LibraryRandomStream random{777};
  std::vector<Start> starts;

  Fixture() {
    for (SoundGroup& g : tables.groups) g.basePitch = 0x1000;
  }

  void emit(std::int32_t word, core::Vec4 place = {16.0f, -32.0f, 48.0f, 16.0f}) {
    const ScenerySoundWorld world{.cars = cars, .factors = scales, .soundMode = soundMode, .listenerOn = listenerOn, .listener = {}, .listenerAngle = 0.0f, .reverb = 0};
    const auto pan = [](std::uint32_t) { return std::int32_t{0}; };
    const auto start = [&](std::int32_t group, std::int32_t, std::int32_t, std::int32_t, std::int32_t flag, HandleRef handle, std::int32_t) { starts.push_back({group, flag, handle}); };
    emitScenerySound(tables, memory, world, word, place, sceneryRandom, random, pan, start);
  }
};

constexpr std::uint32_t kFadeBits = kFadeDown << kFadeShift;

void silentModesAndListener() {
  for (const std::int8_t mode : {kSoundModeEnded, kSoundModeMusicPlayer}) {
    Fixture f;
    f.soundMode = mode;
    f.emit(1);
    f.emit(5);
    CHECK(f.starts.empty() && f.sceneryRandom.state == 12345u);   // nor does word 5 draw
  }
  Fixture off;
  off.listenerOn = false;
  off.emit(1);
  CHECK(off.starts.empty());
  Fixture four;   // word 4 (no type has it) returns before the listener
  four.emit(4);
  CHECK(four.starts.empty() && four.sceneryRandom.state == 12345u);
  Fixture outside;
  outside.emit(6);
  outside.emit(-1);
  CHECK(outside.starts.empty());
}

void aWordStartsItsVoice() {
  Fixture f;
  f.tables.handle(car_handle::fading(2)).word = 0x00300000u | 0x7Cu;   // a fade field left from before, not playing
  f.emit(1);
  CHECK(f.starts.size() == 1 && f.starts[0].group == 0xCB && f.starts[0].flag == 0 && f.starts[0].handle == car_handle::fading(2));
  CHECK(f.tables.handle(car_handle::fading(2)).word == 0x7Cu);   // the fade cleared
  CHECK(f.memory.lastPlaces[1].x == 1.0f && f.memory.lastPlaces[1].y == -2.0f && f.memory.lastPlaces[1].z == 3.0f);   // the place in 1/16
  // Word 0: the rotors, then the second voice on fading(1).
  Fixture zero;
  zero.emit(0);
  CHECK(zero.starts.size() == 2 && zero.starts[0].group == 0xC8 && zero.starts[0].handle == car_handle::fading(0) && zero.starts[1].group == 0xD1 && zero.starts[1].handle == car_handle::fading(1) &&
        zero.starts[1].flag == 0);
  // Word 2's start clears the slide; word 3's does not.
  Fixture two;
  two.memory.slide = -40;
  two.emit(3);
  CHECK(two.memory.slide == -40 && two.starts.size() == 1 && two.starts[0].group == 0xD3 && two.starts[0].handle == car_handle::fading(4));
  two.emit(2);
  CHECK(two.memory.slide == 0 && two.starts.size() == 2 && two.starts[1].group == 0xD2 && two.starts[1].handle == car_handle::fading(3));
}

void theBirdsOneShot() {
  Fixture f;
  core::LibraryRandomStream copy{12345};
  int expected = 0;
  for (int n = 0; n < 20000; ++n) {
    expected += copy.value() % kSceneryOneShotOdds == 0 ? 1 : 0;
    f.emit(5);
  }
  CHECK(expected > 0 && f.starts.size() == static_cast<std::size_t>(expected) && f.sceneryRandom.state == copy.state);   // one draw a call, whatever it gives
  for (const Start& s : f.starts) CHECK(s.group == 0xC9 && s.handle == 0 && s.flag == 1);
  CHECK(f.random.state == 777u);   // the voices' generator is not the scenery's
  Fixture deaf;   // the draw comes before the listener's flag is looked at
  deaf.listenerOn = false;
  deaf.emit(5);
  CHECK(deaf.starts.empty() && deaf.sceneryRandom.state != 12345u);
}

void aPlayingVoiceFollowsOrIsLeft() {
  Fixture f;
  f.tables.handle(car_handle::fading(4)).word = kHandlePlaying;   // plays and holds no voice: the setters change nothing
  f.memory.lastPlaces[3] = {1.0f, -2.0f, 3.0f, 1.0f};
  f.memory.slide = 5;
  f.emit(3);   // the same place: followed, and word 3 lowers the slide
  CHECK(f.starts.empty() && f.memory.slide == 4);
  f.emit(3, {16.0f + 16.0f * 9.5f, -32.0f, 48.0f, 16.0f});   // 9.5 away: a jump, left this field (the last place still moves)
  CHECK(f.starts.empty() && f.memory.slide == 4 && f.memory.lastPlaces[3].x == 10.5f);
  f.emit(3, {16.0f + 16.0f * 9.5f + 16.0f * 9.0f, -32.0f, 48.0f, 16.0f});   // 9 from there: followed
  CHECK(f.memory.slide == 3);
  f.memory.slide = kScenerySlideFloor - 1;   // the slide stops at its floor
  f.emit(3, {16.0f + 16.0f * 18.5f, -32.0f, 48.0f, 16.0f});
  CHECK(f.memory.slide == kScenerySlideFloor - 1);
}

void theStopMarksTheFade() {
  Fixture f;
  for (std::size_t n = 0; n < 5; ++n) f.tables.handle(car_handle::fading(n)).word = 0x7Cu;   // none plays
  fadeScenerySound(f.tables, 1);
  CHECK(f.tables.handle(car_handle::fading(2)).word == 0x7Cu);   // not playing: left
  f.tables.handle(car_handle::fading(2)).word = 0x00500000u | kHandlePlaying;
  fadeScenerySound(f.tables, 1);
  CHECK(f.tables.handle(car_handle::fading(2)).word == (kFadeBits | kHandlePlaying));
  fadeScenerySound(f.tables, 2);   // word 2 marks word 3's handle too, whether or not either plays
  CHECK(f.tables.handle(car_handle::fading(3)).word == 0x7Cu && f.tables.handle(car_handle::fading(4)).word == (kFadeBits | 0x7Cu));
  fadeScenerySound(f.tables, 0);   // word 0 marks its second voice's
  CHECK(f.tables.handle(car_handle::fading(0)).word == 0x7Cu && f.tables.handle(car_handle::fading(1)).word == (kFadeBits | 0x7Cu));
  Tables before = f.tables;
  fadeScenerySound(f.tables, 5);
  fadeScenerySound(f.tables, 4);
  fadeScenerySound(f.tables, 9);
  for (std::size_t n = 0; n < 5; ++n) CHECK(f.tables.handle(car_handle::fading(n)).word == before.handle(car_handle::fading(n)).word);
}

// A course with one ranged monorail (type 1: word 1, fading handle 2) live from node 0 to 100: one bone, an animation of two frames.
SceneryData monorailCourse() {
  SceneryData d;
  d.constants = {kPi, kTwoPi, 0.62831855f, 0.015707964f, 0.10471976f};
  d.angleStart = 1.0f;
  d.skeletons[1].bones.push_back({-1, true, {0.0f, 0.0f, 0.0f, 1.0f}});
  SceneryAnimation a;
  a.rotation = {1, 2, {}};
  a.translation = {1, 2, {1.0f, 2.0f, 3.0f}, 0.5f, {}};
  for (unsigned frame = 0; frame < 2; ++frame) {
    for (std::uint16_t w : {std::uint16_t(1000), std::uint16_t(2000), std::uint16_t(3000)}) a.rotation.words.push_back(w);
    for (std::int16_t w : {std::int16_t(10), std::int16_t(-20), std::int16_t(30)}) a.translation.words.push_back(w);
  }
  d.animations.push_back(a);
  SceneryEvent e;
  e.courses = 0x0FFF;
  e.nodes = {0, 100, -1, -1, -1, -1, -1, -1};
  e.type = 1;
  e.animation = 0;
  e.lightNodes = {10, 20, 30};
  e.ranged = true;
  d.events = {e};
  d.sound = factors();
  return d;
}

SceneryInput atNode5() {
  SceneryInput in;
  in.node = 5;
  in.lap = 1;
  in.lapThreshold = 3;
  in.randomState = 12345;
  return in;
}

// The stage over a state: the monorail's start writes the state's handle only when the run hears places, listener 0's flag is 1 and the mode lets it.
void theStageBindsTheState() {
  const SceneryData course = monorailCourse();
  const ListenerPose listener{{0.0f, 0.0f, 0.0f, 1.0f}, {}, {}};
  const auto run = [&](bool table, bool constants, std::uint8_t flag, std::int8_t mode) {
    auto data = std::make_unique<SimData>();
    data->sound.enabled = table;
    if (constants) data->sound.cars = carsData();
    auto state = std::make_unique<SimState>();
    state->playerSeconds[0].listenerSet = flag;
    state->sound.course.soundMode = mode;
    StateSoundTables(state->sound, data->sound).handle(car_handle::fading(2)).word = 0x00300000u;   // a fade field the start clears
    const std::uint64_t before = stateHash(*state);
    SceneryPool pool;
    stepSceneryWithSound(pool, course, atNode5(), *state, *data, listener);
    CHECK(pool.objects[0].alive && pool.objects[0].type == 1);   // the scenery steps in every case
    const std::uint32_t handle = StateSoundTables(state->sound, data->sound).handle(car_handle::fading(2)).word;
    return std::pair{stateHash(*state) != before, handle};
  };
  CHECK((run(false, true, 1, 0) == std::pair{false, 0x00300000u}));   // no table
  CHECK((run(true, false, 1, 0) == std::pair{false, 0x00300000u}));   // a table and no cars' constants (the V1 layer's data)
  CHECK((run(true, true, 0, 0) == std::pair{false, 0x00300000u}));    // listener 0 not set
  CHECK((run(true, true, 2, 0) == std::pair{false, 0x00300000u}));    // set, but not to 1
  CHECK((run(true, true, 1, kSoundModeEnded) == std::pair{false, 0x00300000u}));
  const auto heard = run(true, true, 1, 0);
  CHECK(heard.first && (heard.second & ~kFadeMask) == 0);              // started: the state moved and the fade field is cleared
}

}  // namespace

int main() {
  silentModesAndListener();
  aWordStartsItsVoice();
  theBirdsOneShot();
  aPlayingVoiceFollowsOrIsLeft();
  theStopMarksTheFade();
  theStageBindsTheState();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("ok\n");
  return 0;
}
