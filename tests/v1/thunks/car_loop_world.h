#pragma once
// The loops over the cars (sim/car_sound_loops.h) in the V1 thunks: the cars, listeners, effect voices and engine records as values read from the game's memory and written back,
// and the callees (the hearing, the engine, the effects) as calls through the registry with the arguments the original passes (docs/behaviour/car-sound.md 1 and 2, slice Q3d-1).
#include <array>
#include <cstdint>

#include "library_record.h"
#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1::globals {

// What a loop works on, as values.
struct CarSoundValues {
  std::array<sim::EffectCar, sim::kEngineCars> cars;
  std::array<sim::EffectListener, 2> listeners;
  sim::CarEffectState effects;
  sim::EngineVoiceTable engines;
};

inline std::uint32_t recordAt(std::uint32_t car) { return kSoundRecords + car * kSoundRecordBytes; }
inline std::uint32_t listenerAt(std::uint32_t view) { return kListeners + view * kListenerBytes; }

inline void readCarSoundValues(Call& call, CarSoundValues& values) {
  for (std::uint32_t car = 0; car < sim::kEngineCars; ++car) values.cars[car] = readEffectCar(call, car);
  for (std::uint32_t view = 0; view < 2; ++view) values.listeners[view] = readEffectListener(call, view);
  values.effects = readEffectState(call, 0, sim::kEngineCars);
  readEngines(call, values.engines, 0, sim::kEngineCars);
}

// What a loop writes of a car's record, a listener's, the effect voices and the engines (the other fields are never changed by a loop).
inline void writeCarSoundValues(Call& call, const CarSoundValues& values) {
  for (std::uint32_t car = 0; car < sim::kEngineCars; ++car) {
    const sim::EffectCar& c = values.cars[car];
    const std::uint32_t at = recordAt(car);
    call.writeU32(at + 0x80, static_cast<std::uint32_t>(c.pan));
    call.writeU32(at + 0x84, static_cast<std::uint32_t>(c.pitchOffset));
    call.writeFloat(at + 0x70, c.distance);
    call.writeFloat(at + 0x74, c.closing);
    call.writeFloat(at + 0x78, c.azimuth);
    call.writeFloat(at + 0x7C, c.elevation);
    call.writeFloat(at + 0x88, c.loudness);
    call.writeFloat(at + 0x8C, c.markLoudness);
    call.writeU8(at + 0x4E, c.surface);
    call.writeU8(at + 0x4F, c.mark);
    call.writeVec4(at + 0x60, c.motion);
    writeCarEffectVoices(call, car, values.effects.cars[car]);
  }
  for (std::uint32_t view = 0; view < 2; ++view) {
    const sim::EffectListener& l = values.listeners[view];
    const std::uint32_t at = listenerAt(view);
    call.writeVec4(at + 0x10, l.previous);
    call.writeVec4(at + 0x30, l.velocity);
    call.writeU8(at + 0x48, l.noted);
    call.writeU8(at + 0x49, l.flag);
    call.writeU8(at + 0x4A, l.jingle);
    call.writeFloat(at + 0x4C, l.halfWidthAngle);
    call.writeFloat(at + 0x50, l.halfHeightAngle);
  }
  writeEngines(call, values.engines, 0, sim::kEngineCars);
  writePassingPool(call, values.effects.passing);
}

// The callees of the loops (sim/car_sound_loops.h's `Calls`): each stores the loop's values, calls the function through the registry with the registers the original sets, and
// (for the hearing, which writes a car's record) reads the cars again.
class LoopCalls {
 public:
  LoopCalls(Call& call, GuestSoundTables& tables, CarSoundValues& values) : call_(call), tables_(tables), values_(values) {}

  bool hear(std::int32_t view, std::int32_t car, sim::EffectCar& record) {
    (void)record;
    const std::uint32_t listener = listenerAt(static_cast<std::uint32_t>(view)), at = recordAt(static_cast<std::uint32_t>(car));
    store();
    call_.setFloatRegister(12, call_.readFloat(listener + 0x24));
    call_.setFloatRegister(13, call_.readFloat(listener + 0x20));
    call_.pushFrame(0x10);
    call_.writeU32(call_.stackPointer(), at + 0x78);
    call_.writeU32(call_.stackPointer() + 8, at + 0x7C);
    const std::int32_t answer = call_.callWith(0x2A1748u, {listener, listener + 0x30, at + 0x10, at + 0x30, at + 0x84, at + 0x70, at + 0x80, at + 0x74});
    call_.popFrame(0x10);
    for (std::uint32_t n = 0; n < sim::kEngineCars; ++n) values_.cars[n] = readEffectCar(call_, n);
    return answer != 0;
  }
  void engine(std::int32_t view, std::int32_t car, const sim::EffectCar& record) {
    store();
    call_.setFloatRegister(12, record.distance);
    call_.setFloatRegister(13, record.loudness);
    call_.setFloatRegister(14, record.markLoudness);
    call_.callWith(0x29AC38u, {static_cast<std::uint32_t>(car), record.engineSet, record.revs, static_cast<std::uint32_t>(record.pitchOffset), static_cast<std::uint32_t>(record.pan),
                               static_cast<std::uint32_t>(view)});
  }
  void roadNoise(std::int32_t car) { plain(0x29DE90u, {static_cast<std::uint32_t>(car)}); }
  void body(std::int32_t car, const sim::EffectCar& record, std::int32_t volume) {
    store();
    call_.setFloatRegister(12, record.distance);
    call_.callWith(0x29C2C8u, {static_cast<std::uint32_t>(car), record.bodyPitch, static_cast<std::uint32_t>(volume), static_cast<std::uint32_t>(record.pitchOffset),
                               static_cast<std::uint32_t>(record.pan)});
  }
  void wind(std::int32_t car, const sim::EffectCar& record) {
    store();
    call_.setFloatRegister(12, record.distance);
    call_.callWith(0x29C488u, {static_cast<std::uint32_t>(car), 0xFFFFFFFFu, 0xFFFFu, static_cast<std::uint32_t>(record.pitchOffset), static_cast<std::uint32_t>(record.pan)});
  }
  void landing(std::int32_t car, std::int32_t view) { plain(0x29D850u, {static_cast<std::uint32_t>(car), static_cast<std::uint32_t>(view)}); }
  void contact(std::int32_t car, std::int32_t view) { plain(0x29D3C8u, {static_cast<std::uint32_t>(car), static_cast<std::uint32_t>(view)}); }
  void surface(std::int32_t car, std::int32_t view) { plain(0x29D150u, {static_cast<std::uint32_t>(car), static_cast<std::uint32_t>(view)}); }
  void tyre(std::int32_t view) { plain(0x29CB88u, {static_cast<std::uint32_t>(view)}); }
  void passing(std::int32_t car, std::int32_t view) { plain(0x29C700u, {static_cast<std::uint32_t>(car), static_cast<std::uint32_t>(view)}); }
  void marks(std::int32_t car, std::int32_t view) { plain(0x29CE10u, {static_cast<std::uint32_t>(car), static_cast<std::uint32_t>(view)}); }
  void mark(std::int32_t car) { plain(0x29E6B8u, {static_cast<std::uint32_t>(car)}); }
  void rain(std::int32_t car) { plain(0x29E6E8u, {static_cast<std::uint32_t>(car)}); }

 private:
  void store() {
    tables_.flush();
    writeCarSoundValues(call_, values_);
  }
  void plain(std::uint32_t address, std::initializer_list<std::uint32_t> arguments) {
    store();
    call_.callWith(address, arguments);
  }

  Call& call_;
  GuestSoundTables& tables_;
  CarSoundValues& values_;
};

static_assert(sim::CarCalls<LoopCalls>);

}  // namespace kamata::v1::globals
