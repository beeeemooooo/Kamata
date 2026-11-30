#include "sim/car_sound_step.h"

#include <array>
#include <cstddef>

#include "sim/car_sound_calls.h"
#include "sim/car_sound_tick.h"
#include "sim/pad_vibration_stage.h"
#include "sim/race_calls.h"
#include "sim/sound_channel_stage.h"
#include "sim/sound_request_stage.h"
#include "sim/state_sound_tables.h"

namespace kamata::sim {
namespace {

// A car's record as the effects read it: the player's sound record where the sim holds one (the cars after its table do not sound) and the sound's part of the record.
EffectCar effectCarOf(const PlayerSoundRecord* player, const CarSoundRecord& sound) {
  EffectCar c;
  c.active = sound.active;
  c.model = sound.model;
  c.carClass = sound.carClass;
  c.motion = sound.motion;
  c.distance = sound.distance;
  c.closing = sound.closing;
  c.azimuth = sound.azimuth;
  c.elevation = sound.elevation;
  c.pan = sound.pan;
  c.pitchOffset = sound.pitchOffset;
  c.loudness = sound.loudness;
  c.markLoudness = sound.markLoudness;
  if (player == nullptr) return c;
  c.engineSet = player->engineSet;
  c.level = player->level;
  c.revs = player->revs;
  c.node = player->node;
  c.previousNode = player->previousNode;
  c.position = player->position;
  c.velocity = player->velocity;
  c.heading = player->angles.y;
  c.speed = player->speed;
  c.kind = player->kind;
  c.bodyPitch = player->bodyPitch;
  c.bodyVolume = player->bodyVolume;
  c.wheels = player->wheels;
  c.surface = player->surface;
  c.mark = player->mark;
  c.damp = player->damp;
  return c;
}

// What the cars' sound writes of a car's record: the hearing's tail and the car's motion, and the two bytes the sound reads and clears (the surface sound's, which the tree writes
// as the pad's request, and the mark's strength).
void storeEffectCar(const EffectCar& c, PlayerSoundRecord* player, CarSoundRecord& sound) {
  sound.motion = c.motion;
  sound.distance = c.distance;
  sound.closing = c.closing;
  sound.azimuth = c.azimuth;
  sound.elevation = c.elevation;
  sound.pan = c.pan;
  sound.pitchOffset = c.pitchOffset;
  sound.loudness = c.loudness;
  sound.markLoudness = c.markLoudness;
  if (player == nullptr) return;
  player->surface = c.surface;
  player->mark = c.mark;
}

// A listener as the effects read it: the state's own words and the words of the player's second record (whether the view is on (the byte 0x1E373D0 of the second one, which
// also keeps the effects off and makes the requests busy: one byte, held there), its node, the marker, the speed the tyres read).
EffectListener effectListenerOf(const SoundListener& l, const PlayerSecondRecord& second) {
  EffectListener e;
  e.active = second.listenerSet == 1;
  e.position = l.position;
  e.previous = l.previous;
  e.velocity = l.velocity;
  e.elevationAngle = l.elevationAngle;
  e.angle = l.angle;
  e.speed = second.lift;
  e.node = second.listenerNode;
  e.noted = second.restart;
  e.flag = l.flag;
  e.jingle = l.jingle;
  e.halfWidthAngle = l.halfWidthAngle;
  e.halfHeightAngle = l.halfHeightAngle;
  return e;
}

void storeEffectListener(const EffectListener& e, SoundListener& l, PlayerSecondRecord& second) {
  l.position = e.position;
  l.previous = e.previous;
  l.velocity = e.velocity;
  l.elevationAngle = e.elevationAngle;
  l.angle = e.angle;
  l.flag = e.flag;
  l.jingle = e.jingle;
  l.halfWidthAngle = e.halfWidthAngle;
  l.halfHeightAngle = e.halfHeightAngle;
  second.restart = e.noted;
}

}  // namespace

CarSoundInput carSoundInputOf(const CameraState& camera) { return {camera.listener, camera.mode == kChaseCamera, camera.focal}; }

void stepCarSoundTick(SimState& state, const SimData& data, const CarSoundInput& input, Events& events) {
  if (!data.sound.hasTable() || data.sound.cars.loaded == 0) return;
  SoundState& sound = state.sound;
  const std::int32_t nodes = data.course.count();

  // The listeners: the first is the camera's (the pose its store left); whether the second view is on is the byte 0x1E373D0, which is also the byte that keeps the effects off.
  std::array<EffectListener, 2> listeners{effectListenerOf(sound.listeners[0], state.playerSeconds[0]), effectListenerOf(sound.listeners[1], state.playerSeconds[1])};
  listeners[0].position = input.listener.position;
  listeners[0].velocity = input.listener.velocity;
  listeners[0].elevationAngle = input.listener.direction.x;
  listeners[0].angle = input.listener.direction.y;

  std::array<EffectCar, kEngineCars> cars;
  for (std::size_t i = 0; i < cars.size(); ++i) cars[i] = effectCarOf(i < state.playerSounds.size() ? &state.playerSounds[i] : nullptr, sound.carRecords[i]);

  StateSoundTables tables(sound, data.sound);
  StateSoundCourse soundCourse(sound.course, state.playerSeconds[1].listenerSet != 0, data.sound, state.race.reverse, nodes);
  LibraryRandomView random(state.libraryRandom);
  const auto panTable = [&data](std::uint32_t weight) { return data.sound.panWeight(weight); };
  const auto channelSink = [&](const ChannelCall& call) { applyChannelCall(tables, call, [&](const SoundEvent& event) { events.sound.push_back(event); }); };
  const auto queuedRequest = [&](std::int32_t id, std::uint32_t volume, std::int32_t ramp) { requestSoundQueued(tables, soundCourse, id, volume, ramp, random, panTable, channelSink); };
  const auto startRequest = [&](std::int32_t id, std::uint32_t volume, std::int32_t ramp) { requestSoundStart(tables, soundCourse, id, volume, ramp, random, panTable, channelSink); };
  const auto askPad = [&](std::int32_t player, std::int64_t kind, std::uint32_t level) {
    if (player < 0 || static_cast<std::size_t>(player) >= state.pads.size()) throw SimFault("car sound: a request for the pad of a player outside the pads");
    askPadChannel(state.pads[static_cast<std::size_t>(player)], static_cast<std::uint32_t>(state.race.gameMode), static_cast<std::int32_t>(state.race.silence), kind, level);
  };
  const auto start = [&](std::int32_t group, std::int32_t pitch, std::int32_t volume, std::int32_t pan, std::int32_t flag, HandleRef handle, std::int32_t ramp) {
    startSound(tables, group, pitch, volume, pan, flag, handle, ramp, random, panTable);
  };
  const auto nodeWord = [&](std::int32_t node) { return CourseView(data.course).flagWord(node); };

  const CarSoundData& k = data.sound.cars;
  CarSoundWorld world{cars, listeners, sound.carEffects, sound.engineVoices, {sound.course.soundMode, state.playerSeconds[1].listenerSet != 0}, k.cone, nodes};
  EngineMix mix;
  mix.mode = sound.course.soundMode;
  mix.optionIsOne = input.chaseCamera;
  mix.ceilings = k.engineCeilings;
  const CarSoundEnvironment environment{data.sound, data.course, mix, sound.carSound.marksEverywhere != 0};
  VoiceServices services{tables, random, panTable, start};
  CarSoundCalls calls(services, world, environment, askPad, queuedRequest);
  static_assert(CarCalls<decltype(calls)>);

  CarSoundConstants constants;
  constants.nearestLimit = k.nearestLimit;
  constants.bedSpeedFloor = k.bedSpeedFloor;
  constants.loweredScale = k.loweredScale;
  constants.focalLength = input.focalLength;
  constants.stillVelocity = k.stillVelocity;
  constants.gameMode = state.race.gameMode;
  constants.musicHeld = sound.globals.musicHeld == 1;
  CarSoundHandles handles;
  handles.beds = {car_handle::bed(0), car_handle::bed(1)};
  handles.jingle = car_handle::jingle();
  for (std::size_t n = 0; n < handles.fading.size(); ++n) handles.fading[n] = car_handle::fading(n);

  stepCarSound(services, calls, world, sound.carSound, constants, handles, soundLevelOptionsOf(data.sound.rampLevels), nodeWord, startRequest);

  for (std::size_t i = 0; i < cars.size(); ++i) storeEffectCar(cars[i], i < state.playerSounds.size() ? &state.playerSounds[i] : nullptr, sound.carRecords[i]);
  for (std::size_t i = 0; i < listeners.size(); ++i) storeEffectListener(listeners[i], sound.listeners[i], state.playerSeconds[i]);
}

}  // namespace kamata::sim
