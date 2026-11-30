#pragma once
// The particles of a car in guest memory (0x209140 from a wheel, 0x2093A8 from the body, 0x209568 the body's burst; also called by
// 0x205D38, 0x206A18 and 0x209658).
#include "particle_map.h"
#include "random_record.h"
#include "sim/particle.h"
#include "wheel_fields.h"

namespace kamata::v1 {

namespace particle_memory {
constexpr std::uint32_t kSmallRing = particle_pool::kSmallRing;       // 0x200 records of 0x50 bytes
constexpr std::uint32_t kLargeRing = particle_pool::kLargeRing;       // 0x180 records
constexpr std::uint32_t kSmallSlot = particle_pool::kCursors;         // the next free slot of each ring
constexpr std::uint32_t kLargeSlot = particle_pool::kCursors + 4;
constexpr std::uint32_t kRecordBytes = particle_pool::kRecordBytes;
constexpr std::uint32_t kTintTable = 0x2E2330;       // a row of four words (three used) for each kind
constexpr std::uint32_t kSpotTable = 0x2E2370;       // a vector for each body spot
constexpr std::uint32_t kClassTable = 0x2E2490;      // five words a class: four selectors, then a float
constexpr std::uint32_t kClassStride = 0x14;
constexpr std::uint32_t kClassValueInRow = 0x10;      // the float, the fifth word of the row

// The tint tables: the car's three values are at +0x460 of the car the record belongs to.
inline sim::ParticleTint readTint(Call& call, std::uint32_t car) {
  sim::ParticleTint tint{};
  for (std::uint32_t kind = 0; kind < 4; ++kind)
    for (std::uint32_t i = 0; i < 3; ++i) tint.byKind[kind][i] = call.readS32(kTintTable + kind * 16 + i * 4);
  for (std::uint32_t i = 0; i < 3; ++i) tint.car[i] = call.readS32(car + 0x460 + i * 4);
  return tint;
}

// A record (particle_map.h, fields-particle.md): [0x00] position, [0x10] velocity, [0x20] the time left, [0x24] the duration, [0x2C] to [0x2E] the colour, [0x30] the phase, [0x32] the
// kind, [0x34] the size, [0x38] to [0x3E] the spin, [0x48] the car it belongs to.
inline void writeParticle(Call& call, std::uint32_t address, const sim::Particle& p, std::uint32_t car) {
  call.writeVec4(address, p.position);
  call.writeVec4(address + 0x10, p.velocity);
  call.writeFloat(address + 0x20, p.remaining);
  call.writeFloat(address + 0x24, p.duration);
  for (std::uint32_t i = 0; i < 3; ++i) call.writeU8(address + 0x2C + i, p.colour[i]);
  call.writeU16(address + 0x30, static_cast<std::uint16_t>(p.phase));
  call.writeU16(address + 0x32, static_cast<std::uint16_t>(p.kind));
  call.writeFloat(address + 0x34, p.size);
  for (std::uint32_t i = 0; i < 4; ++i) call.writeU16(address + 0x38 + 2 * i, static_cast<std::uint16_t>(p.spin[i]));
  call.writeU32(address + 0x48, car);
}
}  // namespace particle_memory

// 0x209140: a particle from wheel `wheel` of the car (the wheel's record: the anchor, the contact word, the lift: wheel_fields.h; the
// car's [0xF0] the axis; gp - 0x5890 the frame word, gp - 0x7B70 the scatter).
inline void spawnWheelParticleOnCar(Call& call, std::uint32_t car, std::uint32_t wheelIndex, bool burst) {
  using namespace particle_memory;
  const std::uint32_t record = car + wheel::kFirstWheelInCar + wheelIndex * wheel::kWheelStride;
  sim::WheelParticleInputs in{};
  in.frameWord = call.readU32(call.globalPointer() - 0x5890);
  in.wheel = static_cast<std::int32_t>(wheelIndex);
  in.burst = burst;
  in.contact = call.readU32(record + wheel::kContact) != 0;
  in.anchor = call.readVec4(record + wheel::kAnchor);
  in.lift = call.readFloat(record + wheel::kLift);
  in.axis = call.readVec4(car + 0xF0);
  in.scatter = call.readFloat(call.globalPointer() - 0x7B70);
  in.tint = readTint(call, car);
  in.random = random_memory::readFirst(call);
  in.slots = {call.readS32(kSmallSlot), call.readS32(kLargeSlot)};
  const sim::ParticleSpawn out = sim::spawnWheelParticle(in);
  if (!out.spawned) return;
  const std::uint32_t ring = out.ring == sim::ParticleRing::Small ? kSmallRing : kLargeRing;
  writeParticle(call, ring + static_cast<std::uint32_t>(out.slot) * kRecordBytes, out.particle, car);
  if (out.ring == sim::ParticleRing::Small) call.writeU32(kSmallSlot, static_cast<std::uint32_t>(out.slots.smallRing));
  else call.writeU32(kLargeSlot, static_cast<std::uint32_t>(out.slots.largeRing));
  random_memory::writeFirst(call, out.random);
}

// 0x2093A8: a particle from a spot of the car's body (the table of spots; gp - 0x7B6C and gp - 0x7B68 the constants).
inline void spawnBodyParticleOnCar(Call& call, std::uint32_t car, std::int32_t selector) {
  using namespace particle_memory;
  const std::int32_t magnitude = selector < 0 ? -selector : selector;
  sim::BodyParticleInputs in{};
  in.selector = selector;
  in.spot = call.readVec4(kSpotTable + static_cast<std::uint32_t>(magnitude - 1) * 16);
  in.sizeScale = call.readFloat(call.globalPointer() - 0x7B6C);
  in.depthScale = call.readFloat(call.globalPointer() - 0x7B68);
  in.tint = readTint(call, car);
  in.random = random_memory::readFirst(call);
  in.smallSlot = call.readS32(kSmallSlot);
  const sim::BodyParticleSpawn out = sim::spawnBodyParticle(in);
  writeParticle(call, kSmallRing + static_cast<std::uint32_t>(out.slot) * kRecordBytes, out.particle, car);
  call.writeU32(kSmallSlot, static_cast<std::uint32_t>(out.smallSlot));
  random_memory::writeFirst(call, out.random);
}

// 0x209568: the body's burst for the car's class ([0x4B4]).
inline void throwBodyBurstFromCar(Call& call, std::uint32_t car) {
  using namespace particle_memory;
  const std::uint32_t row = kClassTable + call.readU32(car + 0x4B4) * kClassStride;
  const sim::BodyBurst burst =
      sim::bodyBurst({call.readS32(row), call.readS32(row + 4), call.readS32(row + 8), call.readS32(row + 12)});
  for (std::int32_t i = 0; i < burst.count; ++i) spawnBodyParticleOnCar(call, car, burst.selectors[static_cast<std::size_t>(i)]);
}

}  // namespace kamata::v1
