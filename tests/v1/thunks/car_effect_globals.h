#pragma once
// The words of the game's memory the cars' effect voices keep (sim/car_effect_state.h): the tables of 20 cars from 0x1D9C108 on, and the game's constants of the effects' volume
// (docs/behaviour/car-sound.md 2, slice Q3c-4). A handle is the address of its word, as for the engine's voices (car_sound_globals.h).
#include <array>
#include <cstdint>

#include "car_sound_globals.h"
#include "sim/car_effect_state.h"
#include "sim/car_body_voices.h"
#include "sim/car_contact_voices.h"
#include "sim/car_mark_voices.h"
#include "sim/passing_voices.h"
#include "sim/race_ambience_voices.h"

namespace kamata::v1::globals {

inline constexpr std::uint32_t kPassingPool = 0x1D9C108, kRideWords = 0x1D9C128, kBodyHandles = 0x1D9C218, kWindHandles = 0x1D9C498, kSurfaceWords = 0x1D9C4E8,
                               kSurfaceHandles = 0x1D9C588, kMarkNodes = 0x1D9C690, kMarkDelays = 0x1D9C6E0;
inline constexpr std::uint32_t kBodyHandleBytes = 0x20, kRideWordBytes = 0xC, kSurfaceWordBytes = 8, kPassingBytes = 8;
inline constexpr std::uint32_t kTyreHandlesFromGp = 0x5A48;  // the tyre handles are at gp - 0x5A48
inline constexpr std::uint32_t kToggleFromGp = 0x62B0;       // the word the crash's request alternates is at gp - 0x62B0
inline constexpr std::uint32_t kRequestsOffByte = 0x1E373D0;  // the byte that keeps the crash from asking
inline constexpr std::uint32_t kWideByte = 0x1E36811;           // the byte that lets every car sound its marks
inline constexpr std::uint32_t kRainHandlesFromGp = 0x5A30;   // the two rain handles are at gp - 0x5A30 and gp - 0x5A2C
inline constexpr std::uint32_t kRoadHandleFromGp = 0x62E8;    // the road's handle is at gp - 0x62E8
inline constexpr std::uint32_t kNodeBitsFromGp = 0x5614;     // the pointer to the table of a word for each course node is at gp - 0x5614

inline std::uint32_t bodyHandle(std::uint32_t car, std::uint32_t part) { return kBodyHandles + car * kBodyHandleBytes + 4 * part; }
inline std::uint32_t windHandle(std::uint32_t car) { return kWindHandles + 4 * car; }

// A car's effect voices: the handles are the addresses of their words, the counters are read.
inline sim::CarEffectVoices readCarEffectVoices(Call& call, std::uint32_t car) {
  sim::CarEffectVoices v;
  for (std::uint32_t part = 0; part < sim::kCarBodyVoices; ++part) v.body[part] = bodyHandle(car, part);
  v.wind = windHandle(car);
  v.tyre = call.globalPointer() - kTyreHandlesFromGp + 4 * car;
  v.surface = kSurfaceHandles + 4 * car;
  v.surfaceTimer = call.readS32(kSurfaceWords + kSurfaceWordBytes * car);
  v.surfaceKind = call.readS32(kSurfaceWords + kSurfaceWordBytes * car + 4);
  v.rideTimer = call.readS32(kRideWords + kRideWordBytes * car);
  v.rideActive = call.readS32(kRideWords + kRideWordBytes * car + 4);
  v.ride = kRideWords + kRideWordBytes * car + 8;
  v.markNode = call.readS32(kMarkNodes + 4 * car);
  v.markDelay = call.readS32(kMarkDelays + 4 * car);
  return v;
}
inline void writeCarEffectVoices(Call& call, std::uint32_t car, const sim::CarEffectVoices& v) {
  call.writeU32(kSurfaceWords + kSurfaceWordBytes * car, static_cast<std::uint32_t>(v.surfaceTimer));
  call.writeU32(kSurfaceWords + kSurfaceWordBytes * car + 4, static_cast<std::uint32_t>(v.surfaceKind));
  call.writeU32(kRideWords + kRideWordBytes * car, static_cast<std::uint32_t>(v.rideTimer));
  call.writeU32(kRideWords + kRideWordBytes * car + 4, static_cast<std::uint32_t>(v.rideActive));
  call.writeU32(kMarkNodes + 4 * car, static_cast<std::uint32_t>(v.markNode));
  call.writeU32(kMarkDelays + 4 * car, static_cast<std::uint32_t>(v.markDelay));
}

inline std::array<sim::PassingVoice, sim::kPassingVoices> readPassingPool(Call& call) {
  std::array<sim::PassingVoice, sim::kPassingVoices> pool;
  for (std::uint32_t place = 0; place < pool.size(); ++place) pool[place] = {call.readS32(kPassingPool + kPassingBytes * place), kPassingPool + kPassingBytes * place + 4};
  return pool;
}

// The records the effects read (the sound record of a car, the record of a listener): the fields of sim/car_effect_inputs.h.
inline constexpr std::uint32_t kListeners = 0x1E37370, kListenerBytes = 0x70, kModeByteAddress = 0x1E37440;
inline sim::EffectCar readEffectCar(Call& call, std::uint32_t car) {
  const std::uint32_t at = kSoundRecords + car * kSoundRecordBytes;
  sim::EffectCar c;
  c.active = call.readU8(at);
  c.model = call.readU8(at + 1);
  c.engineSet = call.readU8(at + 3);
  c.revs = static_cast<std::uint16_t>(call.readU16(at + 8));
  c.heading = call.readFloat(at + 0x24);
  c.kind = call.readU8(at + 0x49);
  c.bodyPitch = static_cast<std::uint16_t>(call.readU16(at + 0x4A));
  c.bodyVolume = static_cast<std::uint16_t>(call.readU16(at + 0x4C));
  c.node = static_cast<std::uint16_t>(call.readU16(at + 0xA));
  c.previousNode = static_cast<std::uint16_t>(call.readU16(at + 0xC));
  c.position = call.readVec4(at + 0x10);
  c.velocity = call.readVec4(at + 0x30);
  c.speed = call.readFloat(at + 0x40);
  c.wheels = call.readU8(at + 0x48);
  c.surface = call.readU8(at + 0x4E);
  c.damp = call.readFloat(at + 0x50);
  c.motion = call.readVec4(at + 0x60);
  c.mark = call.readU8(at + 0x4F);
  c.distance = call.readFloat(at + 0x70);
  c.closing = call.readFloat(at + 0x74);
  c.azimuth = call.readFloat(at + 0x78);
  c.elevation = call.readFloat(at + 0x7C);
  c.pitchOffset = call.readS32(at + 0x84);
  c.pan = call.readS32(at + 0x80);
  c.loudness = call.readFloat(at + 0x88);
  c.markLoudness = call.readFloat(at + 0x8C);
  return c;
}
inline sim::EffectListener readEffectListener(Call& call, std::uint32_t listener) {
  const std::uint32_t at = kListeners + listener * kListenerBytes;
  sim::EffectListener l;
  l.active = call.readU8(at - 0x10) == 1;
  l.position = call.readVec4(at);
  l.previous = call.readVec4(at + 0x10);
  l.velocity = call.readVec4(at + 0x30);
  l.angle = call.readFloat(at + 0x24);
  l.speed = call.readFloat(at + 0x40);
  l.node = static_cast<std::uint16_t>(call.readU16(at + 0x44));
  l.noted = call.readU8(at + 0x48);
  l.flag = call.readU8(at + 0x49);
  l.jingle = call.readU8(at + 0x4A);
  l.halfWidthAngle = call.readFloat(at + 0x4C);
  l.halfHeightAngle = call.readFloat(at + 0x50);
  return l;
}

inline void writePassingPool(Call& call, const std::array<sim::PassingVoice, sim::kPassingVoices>& pool) {
  for (std::uint32_t place = 0; place < pool.size(); ++place) call.writeU32(kPassingPool + kPassingBytes * place, static_cast<std::uint32_t>(pool[place].car));
}

// The word of a course node (the table the global pointer's -0x5614 points at).
inline auto nodeWords(Call& call) {
  const std::uint32_t table = call.readU32(call.globalPointer() - kNodeBitsFromGp);
  return [&call, table](std::int32_t node) { return call.readU32(table + 4u * static_cast<std::uint32_t>(node)); };
}
inline std::int32_t ringNodes(Call& call) { return call.readS32(call.globalPointer() - kRingNodeCountFromGp); }

inline sim::MarkSoundConstants oneScreenMarks(Call& call) {
  return {fromGp(call, 0x6D5C), fromGp(call, 0x6D58), fromGp(call, 0x6D54), fromGp(call, 0x6D50), fromGp(call, 0x6D4C)};
}
inline sim::MarkSoundConstants splitMarks(Call& call) { return {1.0f, 1.0f, fromGp(call, 0x6D48), fromGp(call, 0x6D44), fromGp(call, 0x6D40)}; }
inline void writeMark(Call& call, std::uint32_t car, const sim::EffectCar& record) { call.writeU8(kSoundRecords + car * kSoundRecordBytes + 0x4F, record.mark); }

inline sim::EffectVolume effectVolume(Call& call) { return {fromGp(call, 0x6E20), fromGp(call, 0x6E1C)}; }
// The cap of every effect's volume (the one word gp - 0x6D28).
inline float volumeCap(Call& call) { return fromGp(call, 0x6D28); }

// The voice start 0x2963F0 through the registry with the records stored; the records are read again after it (as the engine's thunk does).
template <class Tables, class Random>
auto voiceStart(Call& call, Tables& tables, Random& random) {
  return [&call, &tables, &random](std::int32_t group, std::int32_t pitch, std::int32_t volume, std::int32_t pan, std::int32_t flag, sim::HandleRef handle, std::int32_t ramp) {
    tables.flush();
    random.flush();
    call.callWith(0x2963F0u, {static_cast<std::uint32_t>(group), static_cast<std::uint32_t>(pitch), static_cast<std::uint32_t>(volume), static_cast<std::uint32_t>(pan),
                              static_cast<std::uint32_t>(flag), handle, static_cast<std::uint32_t>(ramp)});
    tables.reload();
    random.reset();
  };
}

}  // namespace kamata::v1::globals
