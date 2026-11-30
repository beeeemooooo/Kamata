// The cars' engine sound (src/sim/engine_voice_stage.h, engine_bank.h; docs/behaviour/car-sound.md 4): hand-worked values of the level, the start of a layer's voice, the
// choice of an engine's row and a car's engine over two ticks. The generated originals are V0's (tests/v1/v0_cases/v0_case_car_sound.cpp).
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include "check.h"
#include "core/library_random.h"
#include "sim/engine_voice_stage.h"
#include "sim/sim_data.h"
#include "sim/sim_fault.h"
#include "sim/sim_state.h"
#include "sim/state_sound_tables.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

const EngineMix kMix{0, false, {1000, 500, 300, 200, 100}};

EngineLayer layerWith(std::int16_t lowAt, std::int16_t width) {
  EngineLayer layer;
  layer.tone = 3;
  layer.lowAt = lowAt;
  layer.width = width;
  return layer;
}

void levelCases() {
  const EngineLayer layer = layerWith(10, 20);
  CHECK(engineLayerLevel(layer, 10, 0, kMix) == 0);   // held up to the low mark: nothing
  CHECK(engineLayerLevel(layer, 5, 0, kMix) == 0);
  CHECK(engineLayerLevel(layer, 20, 0, kMix) == levelCurve(500.0f, 1000));  // half way up the width
  CHECK(engineLayerLevel(layer, 30, 0, kMix) == 1000 && engineLayerLevel(layer, 255, 0, kMix) == 1000);  // at the ceiling
  CHECK(engineLayerLevel(layer, 30, 0, EngineMix{0, true, kMix.ceilings}) == levelCurve(500.0f, 500));    // the option picks the second ceiling
  CHECK(engineLayerLevel(layer, 30, 0, EngineMix{1, false, kMix.ceilings}) == levelCurve(300.0f, 300));   // a player's car in a mode
  CHECK(engineLayerLevel(layer, 30, 2, kMix) == levelCurve(200.0f, 200));                                  // another car on one screen
  CHECK(engineLayerLevel(layer, 30, 2, EngineMix{1, false, kMix.ceilings}) == levelCurve(100.0f, 100));    // and in a mode
  CHECK(engineLayerLevel(layerWith(0, 0), 4, 0, kMix) == 1000);  // no width: the ceiling at once
}

void startCases() {
  EngineLayer layer = layerWith(5, 20);
  layer.highAt = 3;
  layer.startChance = 255;
  kamata::core::LibraryRandomStream random{1};
  EngineVoiceSlots slots;
  slots.held = {4, 9};
  CHECK(!engineLayerStarts(layer, slots, 0, 2, random) && slots.state[2] == kPartIdle && random.state == 1);  // below the low mark: no draw
  slots.held = {5, 2};
  CHECK(!engineLayerStarts(layer, slots, 0, 2, random) && slots.state[2] == kPartIdle && random.state == 1);  // the other set below the high mark
  slots.held = {5, 3};
  CHECK(engineLayerStarts(layer, slots, 0, 2, random) && slots.state[2] == kPartStarted && random.state != 1);  // a draw of a byte, never over 255
  CHECK(!engineLayerStarts(layer, slots, 0, 2, random));                                                         // started: not again
  slots.state[2] = kPartSilent;
  const std::uint32_t before = random.state;
  CHECK(engineLayerStarts(layer, slots, 1, 2, random) && random.state == before);                                // silent: starts, no draw
  layer.startChance = -1;
  slots.state[4] = kPartIdle;
  CHECK(!engineLayerStarts(layer, slots, 0, 4, random) && slots.state[4] == kPartStarted);  // the chance is under every draw: marked started, and not started
}

void rowCases() {
  EngineSoundTables tables;
  tables.players[4][1] = {47, 0x39B, {1, 2, 3, 4, 5, 6, 7, 8}};
  tables.others[4][1] = {51, 0x39D, {9, 8, 7, 6, 5, 4, 3, 2}};
  CHECK(engineNumber(tables, 0, 4, 1) == 47 && engineNumber(tables, 1, 4, 1) == 47);
  CHECK(engineNumber(tables, 2, 4, 1) == 51 && engineNumber(tables, 19, 4, 1) == 51);
  CHECK(engineRowParameter(tables, 1, 4, 1, 7) == 8 && engineRowParameter(tables, 5, 4, 1, 0) == 9);
  // A record that holds a model, a class or a row's number the loader never keeps is refused, where the original would read past its table.
  const auto refuses = [](auto&& read) {
    try {
      read();
    } catch (const kamata::sim::SimFault&) {
      return true;
    }
    return false;
  };
  CHECK(refuses([&] { engineNumber(tables, 0, kEngineModels, 0); }) && refuses([&] { engineNumber(tables, 0, 0, kEngineClasses); }) && refuses([&] { engineRowParameter(tables, 0, 0, 0, 8); }));
  CHECK(!refuses([&] { engineNumber(tables, 0, kEngineModels - 1, kEngineClasses - 1); }));
}

// A bank with one part that sounds the same tone in both sets, a flat volume curve and a pitch curve of nothing.
EngineBank oneTone() {
  EngineBank bank;
  bank.firstGroup = 7;
  for (std::size_t s = 0; s < kEngineSets; ++s) {
    EngineLayer& layer = bank.layers[s][0];
    layer.tone = 3;
    layer.lowAt = 0;
    layer.width = 4;
    layer.highAt = 0;
    layer.startChance = 255;
    layer.mixWeight = layer.fadeWeight = 0xFF;
    layer.curves.pitchNote = 48;
    layer.curves.pitchSpan = 3072;
    for (std::size_t i = 0; i < kamata::sim::kEngineCurvePoints; ++i) {
      layer.curves.pitch.revs[i] = layer.curves.volume.revs[i] = static_cast<std::int16_t>(1000 * i);
      layer.curves.volume.values[i] = 90;
    }
  }
  return bank;
}

struct Started {
  std::int32_t group, pitch, volume, pan;
  HandleRef handle;
};

// Two ticks of one car's engine: in the first the set is new and the layer has held nothing (a silent voice), in the second it has held a tick and starts.
void engineTicks() {
  auto state = std::make_unique<SimState>();
  const SoundData data;
  StateSoundTables tables(state->sound, data);
  const auto panTable = [](std::uint32_t i) { return static_cast<std::uint16_t>(0x4000 + i); };
  const EngineBank bank = oneTone();
  EngineVoiceSlots slots;
  slots.set = -1;  // no set has sounded
  for (auto& set : slots.handles) set.fill(5);  // every part of both sets holds its voice by the handle of voice 4 (the state names each handle by a number)
  kamata::core::LibraryRandomStream random{9};
  std::vector<Started> starts;
  const auto start = [&starts](std::int32_t group, std::int32_t pitch, std::int32_t volume, std::int32_t pan, HandleRef handle) { starts.push_back({group, pitch, volume, pan, handle}); };
  EngineCar car;
  car.percent = 100;
  EngineCall call;
  call.car = 0;
  call.set = 0;
  call.revs = 2500;
  call.pan = 0x40;
  call.pitchOffset = 0x8000;  // the neutral pitch word of the original: no move
  call.gain = 1.0f;
  call.fade = 1.0f;
  const EngineMix mix{0, false, {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF}};
  soundCarEngine(tables, slots, bank, call, car, mix, random, panTable, start);
  CHECK(starts.empty() && slots.set == 0 && slots.held[0] == 0 && slots.state[0] == kPartSilent);
  soundCarEngine(tables, slots, bank, call, car, mix, random, panTable, start);
  CHECK(slots.held[0] == 1 && starts.size() == 1 && slots.state[0] == kPartStarted);
  if (starts.size() != 1) return;
  CHECK(starts[0].group == 10 && starts[0].handle == 5 && starts[0].pan == 0x40 && starts[0].volume > 0);
  CHECK(starts[0].pitch == enginePitchWord(bank.layers[0][0].curves, 2500));
  soundCarEngine(tables, slots, bank, call, car, mix, random, panTable, start);
  CHECK(slots.held[0] == 2 && starts.size() == 1);  // started: not again
  call.set = 1;                                      // the other set: the held count starts again, the voices of the old set are handed over or stopped
  soundCarEngine(tables, slots, bank, call, car, mix, random, panTable, start);
  CHECK(slots.set == 1 && slots.held[1] == 0 && slots.state[0] == kPartSilent);
  // A set that is not 0 or 1, in the call or in what the car held, is refused before anything is written.
  EngineVoiceSlots before = slots;
  call.set = 2;
  bool refused = false;
  try {
    soundCarEngine(tables, slots, bank, call, car, mix, random, panTable, start);
  } catch (const kamata::sim::SimFault&) {
    refused = true;
  }
  CHECK(refused && slots == before);
  call.set = 0;
  slots.set = 7;
  refused = false;
  try {
    soundCarEngine(tables, slots, bank, call, car, mix, random, panTable, start);
  } catch (const kamata::sim::SimFault&) {
    refused = true;
  }
  CHECK(refused && slots.set == 7);
}

}  // namespace

int main() {
  try {
    levelCases();
    startCases();
    rowCases();
    engineTicks();
  } catch (const kamata::sim::SimFault& fault) {
    std::fprintf(stderr, "refused: %s\n", fault.what());
    return 1;
  }
  if (g_failures != 0) {
    std::fprintf(stderr, "%d checks failed\n", g_failures);
    return 1;
  }
  std::puts("engine_voice_unit: all checks passed");
  return 0;
}
