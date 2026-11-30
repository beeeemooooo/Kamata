#pragma once
// The cars' engine sound, one car for one listener (docs/behaviour/car-sound.md 4): which layers of the engine's bank sound at what level, when a layer's voice starts and how
// the voices follow the car from tick to tick. The functions are the bodies of the game's 0x29A7C8, 0x29A8D8 and 0x29AC38, in the original's order of operations, draws
// and calls; the engine's records, the car's own and the listener's come in as values, and the voices are asked of the sound tables (voice_api.h) and the voice start the
// caller gives. The roles are assumed from the arithmetic.
#include <array>
#include <cstdint>

#include "core/convert.h"
#include "core/double_math.h"
#include "sim/engine_bank.h"
#include "sim/engine_curve.h"
#include "sim/sim_fault.h"
#include "sim/sound_space.h"
#include "sim/voice_api.h"

namespace kamata::sim {

// How the sound is mixed for the listening mode (the game's words at 0x1E37440, 0x1DC0B14 and 0x1E37450): the mode byte (0 one screen; 1 the two-player split), whether the
// word at 0x1DC0B14 is 1 (assumed: a race option), and the five ceilings of a layer's level: [0] and [1] for a player's car on one screen, [2] for it in a mode, [3] and [4]
// for the other cars.
struct EngineMix {
  std::int8_t mode = 0;
  bool optionIsOne = false;
  std::array<std::int32_t, 5> ceilings{};
};

// 0x29A7C8: the level of a layer, from how long its set has held: nothing until `lowAt` ticks, then rising over `width` ticks to the ceiling the listening mode names, through
// the soft curve of 0x2A1410.
inline std::int32_t engineLayerLevel(const EngineLayer& layer, std::int32_t held, std::int32_t car, const EngineMix& mix) {
  const std::size_t pick = car < 2 ? (mix.mode == 0 ? (mix.optionIsOne ? 1u : 0u) : 2u) : (mix.mode == 0 ? 3u : 4u);
  const std::int32_t ceiling = mix.ceilings[pick];
  std::int32_t ticks = core::subtractWrapped(held, layer.lowAt);
  if (ticks < 1) return 0;
  if (ticks < layer.width) ticks = core::multiplyWrapped(ceiling, ticks) / layer.width;
  else ticks = ceiling;
  return levelCurve(static_cast<float>(ticks), ceiling);
}

// 0x29A8D8: whether the voice of a part is started this tick. A part whose voice is silent (state 2) starts; one that has started (state 1) does not. Otherwise the set that
// sounds must have held `lowAt` ticks and the other set at least `highAt`, and then the part is marked started and a draw of a byte decides: not above `startChance`.
template <class Random>
bool engineLayerStarts(const EngineLayer& layer, EngineVoiceSlots& slots, std::int32_t set, std::int32_t part, Random& random) {
  const std::uint8_t state = slots.state[static_cast<std::size_t>(part)];
  if (state == kPartSilent) return true;
  if (state == kPartStarted) return false;
  if (slots.held[static_cast<std::size_t>(set)] < layer.lowAt) return false;
  if (layer.highAt > slots.held[static_cast<std::size_t>((set + 1) & 1)]) return false;
  slots.state[static_cast<std::size_t>(part)] = kPartStarted;
  const std::int16_t draw = static_cast<std::int16_t>(random.value() & 0xFF);
  return layer.startChance >= draw;
}

// What one call of the car's engine sound is given.
struct EngineCall {
  std::int32_t car = 0;          // the car's number (below 2: a player's)
  std::int32_t set = 0;          // the set that sounds this tick
  std::int32_t revs = 0;
  std::int32_t pitchOffset = 0;  // the pitch word 0x2A14A0 moves the pitch by
  std::int32_t pan = 0;
  float closeness = 0;           // the speed of the volume's fall (0x2A14A0) and the pan's pull to its centre (0x29AAF0)
  float gain = 0;
  float fade = 0;
};

// What the car and the listening mode give it: the sound record's speed and level, the engine's volume in percent (0x1E365F0 by the engine's number), and the game's
// constants of the volume (gp - 0x6E28 and gp - 0x6E24: its scale on one screen and in a mode; gp - 0x6D28: its cap).
struct EngineCar {
  float speed = 0, level = 0;
  std::int32_t percent = 0;
  float scaleOneScreen = 0, scaleInMode = 0, volumeCap = 0;
};

// What a layer's voice sounds with: its pitch word and volume.
struct EngineWords {
  std::int32_t pitch, volume;
};

namespace engine_detail {

// A volume as a float cut by the original's conversion.
inline std::int32_t scaled(std::int32_t volume, float factor) { return core::softFloatToInt32(static_cast<float>(volume) * factor); }

// A layer's pitch and volume for `revs` (0x2A2A00 twice), the volume made by the layer's level (from 0x29A7C8), the car's level, the call's gain, fade and closeness, and
// the engine's percentage.
inline EngineWords layerWords(const EngineLayer& layer, std::int32_t revs, std::int32_t level, const EngineCall& call, const EngineCar& car, const EngineMix& mix) {
  std::int32_t pitch = enginePitchWord(layer.curves, revs);
  if (call.car >= 2) pitch = core::addWrapped(core::subtractWrapped(pitch, 0x300), core::multiplyWrapped((call.car - 2) % 5, 0x180));
  std::int32_t volume = engineVolume(layer.curves, revs);
  if (layer.mixWeight < 0xFF) {
    const std::int32_t weight = static_cast<std::int16_t>(layer.mixWeight);
    volume = scaled(volume, (static_cast<float>(weight) + static_cast<float>(0xFF - weight) * car.level) / 255.0f);
  }
  volume = core::multiplyWrapped(volume, level / 0x7F);
  volume = scaled(volume, call.gain);
  if (layer.fadeWeight < 0xFF) {
    const float share = ((1.0f - call.fade) * static_cast<float>(static_cast<std::int16_t>(layer.fadeWeight))) / 255.0f;
    volume = scaled(volume, core::narrow(1.0 - core::widen(share)));
  }
  const bool inMode = mix.mode != 0;
  volume = speedVolume(call.closeness, inMode ? car.scaleInMode : car.scaleOneScreen, volume, car.volumeCap, inMode);
  pitch = shiftedPitch(pitch, call.pitchOffset, 1.0f);
  const std::int32_t percent = core::multiplyWrapped(volume, car.percent) / 100;
  return {pitch, percent > 0xFFFF ? 0xFFFF : percent};
}

// The start of a tick in which the set changed: every part's state is cleared; a part that held a voice in the old set keeps it (the voice moves to the new set's handle) when
// the voice plays and the two sets sound the same tone there, else the voice is stopped.
template <SoundTables Tables>
void changeSet(Tables& tables, EngineVoiceSlots& slots, const EngineBank& bank, std::int32_t set) {
  for (std::size_t part = 0; part < kEngineParts; ++part) {
    slots.state[part] = kPartIdle;
    if (slots.set == -1) continue;
    const HandleRef old = slots.handles[static_cast<std::size_t>(slots.set)][part];
    const std::uint32_t word = tables.handle(old).word;
    if ((word & kHandleHolds) == 0 || (word & kHandlePlaying) == 0 || bank.layers[0][part].tone != bank.layers[1][part].tone) {
      stopHandleAt(tables, old);
    } else {
      swapHandles(tables, slots.handles[static_cast<std::size_t>(set)][part], old);
      slots.state[part] = kPartStarted;
    }
  }
  slots.held[static_cast<std::size_t>(set)] = 0;
}

}  // namespace engine_detail

// 0x29AC38: one car's engine for one listener, this tick. The set that sounds is held a tick longer (or, when it is a new one, the voices of the old set are handed over or
// stopped); then each part, in each set, that has a tone is given its pitch and volume; the part of the sounding set may start its voice (`start`: the game's 0x2963F0, given
// the group, the pitch, the volume, the pan and the handle); a part whose handle holds a voice has the pitch, volume and pan set, or, silent, has its voice stopped when the
// two sets play different tones there. `revs` is what the layers read; the layers that follow the speed read the car's speed in the units of the game (up to 400).
template <SoundTables Tables, class Random, class PanTable, class Start>
void soundCarEngine(Tables& tables, EngineVoiceSlots& slots, const EngineBank& bank, const EngineCall& call, const EngineCar& car, const EngineMix& mix, Random& random,
                    PanTable panTable, Start start) {
  const float speedUnits = car.speed * 400.0f * 60.0f * 60.0f / 300.0f / 1000.0f;
  const std::int32_t speedRevs = 400.0f < speedUnits ? 400 : core::softFloatToInt32(speedUnits);
  const std::int32_t pan = warpedPan(call.pan, call.closeness);
  if (call.set < 0 || static_cast<std::size_t>(call.set) >= kEngineSets) throw SimFault("car sound: an engine's set is not 0 or 1");
  if (slots.set < -1 || slots.set >= static_cast<std::int32_t>(kEngineSets)) throw SimFault("car sound: the set an engine sounded last tick is not -1, 0 or 1");
  const std::size_t set = static_cast<std::size_t>(call.set);
  if (slots.set == call.set) {
    if (slots.held[set] != 0xFF) ++slots.held[set];
  } else {
    engine_detail::changeSet(tables, slots, bank, call.set);
  }
  for (std::size_t part = 0; part < kEngineParts; ++part) {
    for (std::size_t s = 0; s < kEngineSets; ++s) {
      const EngineLayer& layer = bank.layers[s][part];
      if (layer.tone == -1) continue;
      const std::int32_t level = engineLayerLevel(layer, slots.held[s], call.car, mix);
      const EngineWords words = engine_detail::layerWords(layer, layer.followsSpeed != 0 ? speedRevs : call.revs, level, call, car, mix);
      const HandleRef handle = slots.handles[s][part];
      if (s == set && engineLayerStarts(layer, slots, call.set, static_cast<std::int32_t>(part), random)) {
        if (words.volume == 0) {
          slots.state[part] = kPartSilent;
        } else {
          start(core::addWrapped(bank.firstGroup, layer.tone), words.pitch, words.volume, pan, handle);
          slots.state[part] = kPartStarted;
        }
      }
      const std::uint32_t word = tables.handle(handle).word;
      if ((word & kHandleHolds) == 0) continue;
      if (words.volume != 0) {
        setHandlePitchAndVolume(tables, handle, static_cast<std::uint16_t>(words.pitch), static_cast<std::uint16_t>(words.volume), panTable);
        setHandlePan(tables, handle, pan, mix.mode == 1, random, panTable);
      } else if (s == set && (word & kHandlePlaying) != 0 && slots.state[part] == kPartStarted && bank.layers[0][part].tone != bank.layers[1][part].tone &&
                 stopHandleAt(tables, handle)) {
        slots.state[part] = kPartSilent;
      }
    }
  }
  slots.set = call.set;
}

}  // namespace kamata::sim
