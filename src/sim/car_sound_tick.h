#pragma once
// The cars' sound for one tick: the body of the main loop's sound call (0x29F990; docs/behaviour/car-sound.md 1, slice Q3d-1) up to its call of the flush (0x294F08, sound_flush_stage.h):
// the listeners' velocities, the master volume's fade, the beds, the fading handles, the two views' cars (the loops of car_sound_loops.h) and the course's reverb, the music's ramp or
// the jingle, the records the next tick reads, the stops at the end of the race, and the announcer's queue. Every step is the original's, in its order, composed of the functions the
// other headers hold; what the loader gives (the constants, the handles, the options) and what the callees need (the hearing and the effects, in `Calls`) come in by meaning.
// The roles are assumed from the arithmetic.
#include <algorithm>
#include <array>
#include <cstdint>

#include "core/atan.h"
#include "core/vec4.h"
#include "sim/announcer_queue.h"
#include "sim/car_sound_loops.h"
#include "sim/car_sound_state.h"
#include "sim/race_sound_beds.h"
#include "sim/sound_master.h"

namespace kamata::sim {

// The full level of the master volume and the share of it the fade reaches.
inline constexpr std::int32_t kMasterFull = 0x3FFF;

// The master volume's fade, one tick: the level goes from full to 0 (-1) or from 0 to full (1) over `count` ticks, and the fade ends (the direction 0) with the last.
inline void stepMasterFade(SoundCommon& common, MasterFade& fade) {
  const bool out = fade.direction == -1;
  if (!out && fade.direction != 1) return;
  const std::int32_t reached = out ? 0 : kMasterFull;
  if (fade.count < fade.step + 1) {
    fade.step += 1;
    setMasterVolume(common, static_cast<std::uint16_t>(reached), static_cast<std::uint16_t>(reached));
    fade.direction = 0;
    return;
  }
  std::int32_t level = reached;
  if (0 < fade.count) {
    const std::int32_t share = ((fade.step + 1) * kMasterFull) / fade.count;
    if (out) level = std::max(kMasterFull - share, 0);
    else level = std::min(share, kMasterFull);
  }
  fade.step += 1;
  setMasterVolume(common, static_cast<std::uint16_t>(level), static_cast<std::uint16_t>(level));
}

// The width and height of the view (halves of 640 and 480) the screen-edge angles are made from, and the factor a velocity is scaled by.
inline constexpr float kViewHalfWidth = 320.0f, kViewHalfHeight = 240.0f, kVelocityScale = 60.0f;

// The angle a half-extent of the view's box (`half` over the focal length) makes: its arctangent, taken positive.
inline float viewEdgeAngle(float half, float focalLength) {
  const float angle = core::arctangent(half / focalLength);
  return 0.0f < angle ? angle : -angle;
}

// What the game and the loader give the cars' sound each tick, as values.
struct CarSoundConstants {
  float nearestLimit = 0;      // gp - 0x6D34: the farthest a car's distance is looked for (0x29F310)
  float bedSpeedFloor = 0;     // gp - 0x6D30: the first car's speed the beds sound below
  float loweredScale = 0;      // gp - 0x6D2C: the music's level while the announcer talks
  float focalLength = 0;       // 0x1DE0CB0: the camera's
  core::Vec4 stillVelocity;    // 0x312280: the velocity of a listener that jumped
  std::int32_t gameMode = 0;   // 0x1DC0140: 0 before the race (the first ramp is a third of the options' level)
  bool musicHeld = false;      // `SoundGlobals::musicHeld` (gp - 0x62D0, 0x3343A0) == 1: the music's level is left alone (ramp 2's fade raises it, D724)
};

// The handles of the race's own voices: the two beds, the jingle and the five fading ones.
struct CarSoundHandles {
  std::array<HandleRef, 2> beds{};
  HandleRef jingle = 0;
  std::array<HandleRef, 5> fading{};
};

// 0x29F990 before its call of the flush. `calls` makes a car's sound (car_sound_loops.h), `nodeWord` is the course's word of a node, `services` the tables, the generator, the pan weights and the voice start (0x2963F0), `request` the
// announcer's request to start (0x2A08E0).
template <class Services, CarCalls Calls, class NodeWord, class Request>
void stepCarSound(Services& services, Calls& calls, CarSoundWorld& world, CarSoundState& state, const CarSoundConstants& k, const CarSoundHandles& handles,
                  const SoundLevelOptions& options, NodeWord nodeWord, Request request) {
  auto& [tables, random, panTable, start] = services;
  const std::int8_t mode = world.mode.mode;
  std::array<EffectListener, 2>& listeners = world.listeners;
  if (mode == 1) {
    for (std::size_t view = 0; view < listeners.size(); ++view) {
      EffectListener& listener = listeners[view];
      if (listener.flag == 0) {
        listener.velocity = core::scale(core::subtract(listener.position, listener.previous), kVelocityScale);
      } else {
        listener.velocity = k.stillVelocity;
        if (view == 0) modulateBeds(tables, handles.beds, true, random, panTable);  // the split mode: this branch runs only in it (mode 1)
      }
    }
  }
  stepMasterFade(tables.common(), state.fade);
  if (static_cast<std::uint8_t>(mode) < 2) {  // the byte unsigned: the mode 0xFF is not under 2 here (0x29FB68 is an sltiu)
    soundBeds(tables, mode, world.mode.effectsOff, world.cars[0].speed, k.bedSpeedFloor, handles.beds, start);
    stepFadingHandles(tables, handles.fading, panTable);
    for (std::int32_t view = 0; view < 2; ++view) {
      EffectListener& listener = listeners[static_cast<std::size_t>(view)];
      if (!listener.active) continue;
      listener.halfWidthAngle = viewEdgeAngle(kViewHalfWidth, k.focalLength);
      listener.halfHeightAngle = viewEdgeAngle(kViewHalfHeight, k.focalLength);
      soundFirstCars(tables, calls, world, view);
      soundOtherCars(tables, calls, world, view);
      state.running = 1;
      if (view == 0) {
        const float nearest = mode == 1 ? nearestCarDistance(world.cars, k.nearestLimit) : 0.0f;
        state.reverb = setNodeReverbs(tables, nodeWord, listeners[0].node, listeners[1].node, mode, world.mode.effectsOff, nearest);
      }
    }
    if (mode == 0) {
      followMusicLevel(tables, options, k.musicHeld, k.loweredScale);
      const std::uint16_t level = optionLevel(options, 0);
      setRampLevel(tables, 0, k.gameMode == 0 ? static_cast<std::uint16_t>(level / 3) : level);
    } else {
      soundJingle(tables, listeners[0].jingle, handles.jingle, start);
    }
    for (EffectListener& listener : listeners) listener.previous = listener.position;
    listeners[1].flag = 0;
    listeners[0].flag = 0;
    for (EffectCar& car : world.cars) car.motion = car.velocity;
  } else if (state.running == 1) {
    stopRaceSounds(tables, world.cars, world.effects, world.engines);
    stopOtherEngines(tables, world.engines);
    stopPassingVoices(tables, world.effects.passing);
    state.running = 0;
  }
  stepAnnouncerQueue(tables, request);
}

}  // namespace kamata::sim
