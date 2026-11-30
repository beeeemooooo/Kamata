// The cars' effect voices (src/sim/car_*_voices.h; docs/behaviour/car-sound.md 2, slice Q3c-4): hand-worked values of the pool of passing voices, the wind's start and the
// passing sound's start. The generated originals are V0's (tests/v1/v0_cases/v0_case_car_effects.cpp).
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include "check.h"
#include "core/library_random.h"
#include "sim/car_body_voices.h"
#include "sim/car_contact_voices.h"
#include "sim/car_mark_voices.h"
#include "sim/passing_voices.h"
#include "sim/race_ambience_voices.h"
#include "sim/sim_data.h"
#include "sim/sim_fault.h"
#include "sim/sim_state.h"
#include "sim/state_sound_tables.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

struct Started {
  std::int32_t group, pitch, volume, pan, flag;
  HandleRef handle;
  std::int32_t ramp;
};

// The place of a car in the pool: its own, else the last free one, else none.
void poolCases() {
  auto state = std::make_unique<SimState>();
  const SoundData data;
  StateSoundTables tables(state->sound, data);
  std::array<PassingVoice, kPassingVoices> pool{};
  for (std::size_t place = 0; place < pool.size(); ++place) pool[place] = {static_cast<std::int32_t>(10 + place), static_cast<HandleRef>(1 + place)};
  CHECK(passingPlace(tables, pool, 12) == 2);  // its own place
  CHECK(passingPlace(tables, pool, 99) == 3);  // none is playing: the last place
  state->sound.handles[3].word = kHandlePlaying;
  CHECK(passingPlace(tables, pool, 99) == 2);
  for (auto& handle : state->sound.handles) handle.word = kHandlePlaying;
  CHECK(passingPlace(tables, pool, 99) == -1);  // all playing
  CHECK(passingPlace(tables, pool, 10) == 0);
}

// A wind that does not play starts with the group's base pitch (-1 asks for it) and the speed-moved volume; its voice is then set (the handle holds nothing: no change).
void windCases() {
  auto state = std::make_unique<SimState>();
  SoundData data;
  state->sound.groups[kWindGroup].basePitch = 0x1234;
  StateSoundTables tables(state->sound, data);
  const auto panTable = [](std::uint32_t i) { return static_cast<std::uint16_t>(0x4000 + i); };
  kamata::core::LibraryRandomStream random{3};
  std::vector<Started> starts;
  const auto start = [&starts](std::int32_t group, std::int32_t pitch, std::int32_t volume, std::int32_t pan, std::int32_t flag, HandleRef handle, std::int32_t ramp) {
    starts.push_back({group, pitch, volume, pan, flag, handle, ramp});
  };
  CarEffectVoices voices;
  voices.wind = 7;
  soundCarWind(tables, voices, 0.0f, -1, 1000, 0x8000, 0x40, 65535.0f, false, random, panTable, start);
  CHECK(starts.size() == 1 && starts[0].group == kWindGroup && starts[0].pitch == 0x1234 && starts[0].volume == levelCurve(1000.0f, 0xFFFF) && starts[0].pan == 0x40 &&
        starts[0].handle == 7 && starts[0].flag == 0 && starts[0].ramp == 0);
  state->sound.handles[6].word = kHandlePlaying;  // playing: no new start
  soundCarWind(tables, voices, 0.0f, -1, 1000, 0x8000, 0x40, 65535.0f, false, random, panTable, start);
  CHECK(starts.size() == 1);
}

// A car passing the listener starts its sound when it is closing fast enough and the listener lies on the line of its velocity; it takes the place and the pan is mirrored.
void passingCases() {
  auto state = std::make_unique<SimState>();
  const SoundData data;
  StateSoundTables tables(state->sound, data);
  const auto panTable = [](std::uint32_t i) { return static_cast<std::uint16_t>(0x4000 + i); };
  kamata::core::LibraryRandomStream random{3};
  std::vector<Started> starts;
  const auto start = [&starts](std::int32_t group, std::int32_t pitch, std::int32_t volume, std::int32_t pan, std::int32_t flag, HandleRef handle, std::int32_t ramp) {
    starts.push_back({group, pitch, volume, pan, flag, handle, ramp});
  };
  std::array<PassingVoice, kPassingVoices> pool{};
  for (std::size_t place = 0; place < pool.size(); ++place) pool[place] = {-1, static_cast<HandleRef>(1 + place)};
  EffectCar car;
  car.position = {0, 0, 0, 1};
  car.velocity = {0, 0, 20, 0};
  car.speed = 30;
  car.closing = 50;
  car.distance = 5;
  car.pan = 0xC0;  // above 0x7F: mirrored to 0x3F, plus 0x80
  EffectListener listener;
  listener.position = {1, 0, 4, 1};  // on the segment's line, a fifth of the way along
  listener.halfHeightAngle = listener.halfWidthAngle = 100;
  const PassingConstants k{0.8f, 0.8f, 0.3f, 65530.0f};
  soundPassingCar(tables, pool, 5, car, listener, false, k, 100, false, random, panTable, start);
  CHECK(starts.size() == 1 && starts[0].group == kPassingGroup && starts[0].pitch == -1 && starts[0].volume == 0xFFFA && starts[0].pan == 0x3F + 0x80 && starts[0].flag == 1 &&
        starts[0].handle == 4 && pool[3].car == 5);  // the last free place, the car's number noted
  car.closing = 40;  // not over 40: nothing
  pool[3].car = -1;
  starts.clear();
  soundPassingCar(tables, pool, 5, car, listener, false, k, 100, false, random, panTable, start);
  CHECK(starts.empty() && pool[3].car == -1);
}

// The marks' sound is chosen by the game's mode: the split's (1) sounds the near group for a close car and clears the mark; another mode (2) does nothing (V0 holds the two
// sounds it chooses between: 0x29E6B8's own tail jumps into the entries of 0x29DE90's generated body, which the harness cannot enter).
void markCases() {
  auto state = std::make_unique<SimState>();
  const SoundData data;
  StateSoundTables tables(state->sound, data);
  kamata::core::LibraryRandomStream random{3};
  std::vector<Started> starts;
  const auto start = [&starts](std::int32_t group, std::int32_t pitch, std::int32_t volume, std::int32_t pan, std::int32_t flag, HandleRef handle, std::int32_t ramp) {
    starts.push_back({group, pitch, volume, pan, flag, handle, ramp});
  };
  EffectCar car;
  car.mark = 0xFF;  // no shortfall: the group's own pitch
  car.distance = 10;
  car.markLoudness = 1;
  car.pan = 0x40;
  EffectListener first;
  first.halfHeightAngle = first.halfWidthAngle = 100;
  const MarkSoundConstants k{1.0f, 1.0f, 0.3f, 0.3f, 0.01f};
  soundCarMark(tables, 2, 0, car, first, true, k, k, 65535.0f, random, start);
  CHECK(starts.empty() && car.mark == 0xFF);
  soundCarMark(tables, 1, 0, car, first, true, k, k, 65535.0f, random, start);
  CHECK(starts.size() == 1 && starts[0].group == kMarkNearGroup && starts[0].volume == 0xFFFF && starts[0].pan == 0x40 && starts[0].flag == 1 && starts[0].handle == 0 && car.mark == 0);
  soundCarMark(tables, 1, 0, car, first, true, k, k, 65535.0f, random, start);  // no mark left: nothing
  CHECK(starts.size() == 1);
}

}  // namespace

// The landing: the ground distance is the root of the squared x and z differences (the height does not count); a car on a road with the angle below its limit only keeps the surface
// voice sounding (started when it does not play, the timer renewed); past the limit the group sounds once and notes the edge's kind; a crash of a model 10 car adds the heavy
// car's group, and while its kind sounds only the surface voice is kept.
void landingCases() {
  CHECK(groundDistance({1, 100, 2, 0}, {4, -7, 6, 0}) == 5.0f);
  auto state = std::make_unique<SimState>();
  const SoundData data;
  StateSoundTables tables(state->sound, data);
  std::vector<Started> starts;
  const auto start = [&starts](std::int32_t group, std::int32_t pitch, std::int32_t volume, std::int32_t pan, std::int32_t flag, HandleRef handle, std::int32_t ramp) {
    starts.push_back({group, pitch, volume, pan, flag, handle, ramp});
  };
  const std::array<std::int32_t, kPitchStepCount> steps{};
  LandingConstants k;
  k.loudnessCeiling = 100000.0f;
  k.risingLimit = k.fallingLimit = 1.0e9f;  // never the whole volume
  k.first = {1.0e9f, 1.0f, 1.0f};
  k.second = {1.0e9f, 1.0f, 1.0f};
  CarEffectVoices voices;
  voices.surface = 5;
  voices.ride = 6;
  EffectCar car;
  car.speed = 29.0f;  // loudness 42000: a crash
  car.model = 10;
  const LandingNode node;
  const LandingStack stack;
  const HearingEnd listener;
  soundCarLanding(tables, voices, car, node, stack, listener, 0.0f, {}, k, 70000.0f, HearingConstants{}, std::span<const std::int32_t, kPitchStepCount>(steps), start);
  CHECK(starts.size() == 1 && starts[0].group == kSurfaceGroup && starts[0].handle == 5 && starts[0].flag == 0);  // the angle is below the limit: the surface voice
  CHECK(voices.surfaceTimer == kLandingSurfaceTimer && voices.surfaceKind == 0);
  starts.clear();
  k.first.angleLimit = k.second.angleLimit = -1.0e9f;  // past the limit: the landing
  soundCarLanding(tables, voices, car, node, stack, listener, 0.0f, {}, k, 70000.0f, HearingConstants{}, std::span<const std::int32_t, kPitchStepCount>(steps), start);
  CHECK(starts.size() == 2 && starts[0].group == kCrashGroup && starts[0].flag == 1 && starts[0].handle == 0 && starts[1].group == kHeavyCarGroup);
  CHECK(voices.surfaceKind == kSecondEdgeKind);  // the two edges are as near: the first is not nearer
  starts.clear();
  soundCarLanding(tables, voices, car, node, stack, listener, 0.0f, {}, k, 70000.0f, HearingConstants{}, std::span<const std::int32_t, kPitchStepCount>(steps), start);
  CHECK(starts.size() == 1 && starts[0].group == kSurfaceGroup);  // its kind sounds already: the surface voice, which does not play
  starts.clear();
  state->sound.handles[4].word = kHandlePlaying;  // the handle 5
  soundCarLanding(tables, voices, car, node, stack, listener, 0.0f, {}, k, 70000.0f, HearingConstants{}, std::span<const std::int32_t, kPitchStepCount>(steps), start);
  CHECK(starts.empty());  // and plays: nothing starts
}

int main() {
  try {
    poolCases();
    windCases();
    passingCases();
    markCases();
    landingCases();
  } catch (const kamata::sim::SimFault& fault) {
    std::fprintf(stderr, "refused: %s\n", fault.what());
    return 1;
  }
  if (g_failures != 0) {
    std::fprintf(stderr, "%d checks failed\n", g_failures);
    return 1;
  }
  std::puts("car_voice_unit: all checks passed");
  return 0;
}
