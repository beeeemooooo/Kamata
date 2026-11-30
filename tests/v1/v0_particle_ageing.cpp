// V0 for the particles' ageing (src/sim/particle_ageing.h, docs/behaviour/fields-particle.md; K3b B2b, register D32): the generated `0x2090B8` (which calls `0x208BE0` for
// each particle that has time left) against `sim::stepParticles` over a real image whose pool is fuzzed. The generated function runs on the machine of the oracle's entry
// snapshot (its callees, the random fraction, the vector helpers and the float to unsigned, are the generated tree's); the port runs over the state the loader reads from
// the same memory. Compared: every field of every record of the pool, the ring cursors and the first random stream's state.
//
//   v0_particle_ageing <tree.kotr> [--iterations N] [--seed S]
//
// Skipped (77) without the snapshot. Fuzzed: every record (live and dead, the four phases and one beyond, the four kinds, the times around the time step, the positions
// around the owner's box and the floor height, the alpha, the texture offsets and steps, a zero duration), the owners' velocity, matrix and tint, the stream's state.
// The owners are the pool's cars; their footprints and the data section's constants are the image's.
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "oracle_import/oracle_tree.h"
#include "sim/particle_step.h"
#include "sim_data_load.h"
#include "sim_image.h"
#include "thunks/particle_map.h"
#include "tree_machine.h"
#include "v0.h"

extern "C++" {
void sub_002090B8_0x2090b8(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00208BE0_0x208be0(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
}

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;
using kamata::v0::Rng;
namespace pool = kamata::v1::particle_pool;

constexpr int kExitSkip = 77;
constexpr std::uint32_t kGlobalPointer = kamata::v1::image_layout::kGlobalPointer;
constexpr std::uint32_t kCarPool = kamata::v1::image_layout::kCarPool, kCarBytes = 0xEE0u;
constexpr std::uint32_t kCarCount = static_cast<std::uint32_t>(kamata::sim::kMaxRaceCars);

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

void put32(std::span<std::uint8_t> ram, std::uint32_t address, std::uint32_t value) { std::memcpy(ram.data() + address, &value, 4); }
void put16(std::span<std::uint8_t> ram, std::uint32_t address, std::uint16_t value) { std::memcpy(ram.data() + address, &value, 2); }
std::uint32_t get32(std::span<const std::uint8_t> ram, std::uint32_t address) {
  std::uint32_t value = 0;
  std::memcpy(&value, ram.data() + address, 4);
  return value;
}
float getFloat(std::span<const std::uint8_t> ram, std::uint32_t address) { return std::bit_cast<float>(get32(ram, address)); }
void putFloat(std::span<std::uint8_t> ram, std::uint32_t address, float value) { put32(ram, address, std::bit_cast<std::uint32_t>(value)); }

// A float in [-span, span], in 1/1000 steps.
float around(Rng& rng, float span) { return span * (static_cast<float>(rng.below(2001)) - 1000.0f) / 1000.0f; }

// A coordinate chosen to land on either side of the owner's box: inside, at its edge, between the edge and the edge plus the margin of phase 1, outside, far away.
float coordinate(Rng& rng, float box) {
  const float sign = rng.coin() ? 1.0f : -1.0f;
  switch (rng.below(9)) {
    case 0: return 0.0f;
    case 1: return sign * box * 0.5f;
    case 2: return sign * box;
    case 3: return sign * (box + 0.25f);
    case 4: return sign * (box + 0.5f);
    case 5: return sign * (box + 0.75f);
    case 6: return sign * (box + 3.0f);
    case 7: return -0.0f;
    default: return around(rng, 4.0f);
  }
}

void fuzzRecord(std::span<std::uint8_t> ram, std::uint32_t at, Rng& rng, float timeStep, float floorHeight) {
  const std::uint32_t owner = kCarPool + rng.below(kCarCount) * kCarBytes;
  const float boxX = getFloat(ram, owner + 0x60), boxZ = getFloat(ram, owner + 0x68);
  const std::uint32_t live = rng.below(8);
  float remaining;
  switch (rng.below(7)) {  // the time left: none, the end of it (a tick or part of one), a little, a lot
    case 0: remaining = 0.0f; break;
    case 1: remaining = -0.5f; break;
    case 2: remaining = timeStep; break;
    case 3: remaining = timeStep * 0.5f; break;
    case 4: remaining = timeStep * 1.5f; break;
    default: remaining = 0.01f * static_cast<float>(rng.below(300)); break;
  }
  if (live == 0) remaining = 0.0f;
  const auto timeOrZero = [&] { return rng.below(10) == 0 ? 0.0f : 0.01f * static_cast<float>(1 + rng.below(300)); };
  putFloat(ram, at + 0x00, coordinate(rng, boxX));
  putFloat(ram, at + 0x04, rng.coin() ? floorHeight + around(rng, 0.5f) : around(rng, 3.0f));
  putFloat(ram, at + 0x08, coordinate(rng, boxZ));
  putFloat(ram, at + 0x0C, rng.coin() ? 1.0f : 0.0f);
  for (std::uint32_t lane = 0; lane < 3; ++lane) putFloat(ram, at + 0x10 + 4 * lane, around(rng, 6.0f));
  putFloat(ram, at + 0x1C, rng.coin() ? 1.0f : 0.0f);
  putFloat(ram, at + 0x20, remaining);
  putFloat(ram, at + 0x24, timeOrZero());
  putFloat(ram, at + 0x28, timeOrZero());
  for (std::uint32_t i = 0; i < 4; ++i) ram[at + 0x2C + i] = static_cast<std::uint8_t>(rng.u32());
  if (rng.below(4) == 0) ram[at + 0x2F] = static_cast<std::uint8_t>(rng.below(16));  // around the kill threshold of the plain kinds
  static const std::int32_t phases[] = {0, 0, 1, 1, 2, 3, 3, 4, -1};
  put16(ram, at + 0x30, static_cast<std::uint16_t>(phases[rng.below(9)]));
  put16(ram, at + 0x32, static_cast<std::uint16_t>(rng.below(4)));
  putFloat(ram, at + 0x34, around(rng, 30.0f));
  for (std::uint32_t i = 0; i < 4; ++i) put16(ram, at + 0x38 + 2 * i, static_cast<std::uint16_t>(rng.coin() ? static_cast<std::int32_t>(rng.below(81)) - 40 : static_cast<std::int32_t>(rng.u32() & 0xFFFFu)));
  for (std::uint32_t i = 0; i < 4; ++i) put16(ram, at + 0x40 + 2 * i, static_cast<std::uint16_t>(rng.coin() ? static_cast<std::int32_t>(rng.below(1023)) - 511 : static_cast<std::int32_t>(rng.u32() & 0xFFFFu)));
  put32(ram, at + 0x48, owner);
  put32(ram, at + 0x4C, rng.u32());
}

void fuzzOwners(std::span<std::uint8_t> ram, Rng& rng) {
  for (std::uint32_t c = 0; c < kCarCount; ++c) {
    const std::uint32_t car = kCarPool + c * kCarBytes;
    for (std::uint32_t lane = 0; lane < 3; ++lane) putFloat(ram, car + 0xF0 + 4 * lane, around(rng, 3.0f));
    putFloat(ram, car + 0xFC, rng.coin() ? 1.0f : 0.0f);
    for (std::uint32_t i = 0; i < 16; ++i) putFloat(ram, car + 0x3E0 + 4 * i, around(rng, 2.0f));
    for (std::uint32_t i = 0; i < 3; ++i) put32(ram, car + 0x460 + 4 * i, rng.below(300));
  }
}

}  // namespace

int main(int argc, char** argv) {
  const char* path = nullptr;
  unsigned iterations = 3000;
  std::uint64_t seed = 0x50415254ull;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--iterations") == 0 && i + 1 < argc) iterations = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10);
    else path = argv[i];
  }
  std::vector<std::uint8_t> file;
  if (path == nullptr || !readFile(path, file)) {
    std::printf("SKIP: no snapshot file%s%s\n", path ? " at " : "", path ? path : "");
    return kExitSkip;
  }
  auto opened = TreeReader::open(file);
  if (!opened.ok()) {
    std::printf("ERROR: %s: %s\n", path, opened.error.c_str());
    return 2;
  }
  TreeReader reader = std::move(opened.value);
  kamata::v1::TreeMachine machine;
  TreeRecord record;
  bool loaded = false;
  while (reader.next(record)) {
    if (record.kind != TreeRecordKind::Entry) continue;
    const char* why = nullptr;
    if (!machine.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
      std::printf("ERROR: %s\n", why);
      return 2;
    }
    loaded = true;
    break;
  }
  if (!loaded) {
    std::printf("ERROR: no entry record in %s\n", path);
    return 2;
  }
  const std::vector<std::uint8_t> baseRam(machine.ram().begin(), machine.ram().end());
  const std::vector<std::uint8_t> baseScratch(machine.scratchpad().begin(), machine.scratchpad().end());
  std::vector<std::string> loaderErrors;
  const auto data = kamata::v1::loadData({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
  machine.withCall([&](kamata::v1::Call& call) { kamata::v1::loadTables(call, *data); });
  machine.registerFunction(0x2090B8u, &sub_002090B8_0x2090b8);
  machine.registerFunction(0x208BE0u, &sub_00208BE0_0x208be0);

  const float timeStep = data->constants.timeStep, floorHeight = data->constants.particles.ageing.floorHeight;
  Rng rng(seed);
  unsigned compared = 0, refused = 0, poolDiffs = 0, streamDiffs = 0, printed = 0;
  std::uint64_t aged = 0, streamMoved = 0;
  for (unsigned n = 0; n < iterations; ++n) {
    std::memcpy(machine.mutableRam().data(), baseRam.data(), baseRam.size());
    std::memcpy(machine.mutableScratchpad().data(), baseScratch.data(), baseScratch.size());
    std::span<std::uint8_t> ram = machine.mutableRam();
    fuzzOwners(ram, rng);
    put32(ram, kGlobalPointer - 0x5BECu, rng.u32());
    const std::uint32_t density = 1 + rng.below(8);  // some pools nearly empty, some full of live particles
    for (std::uint32_t i = 0; i < pool::kSmallCount + pool::kLargeCount; ++i) {
      const std::uint32_t at = i < pool::kSmallCount ? pool::kSmallRing + i * pool::kRecordBytes : pool::kLargeRing + (i - pool::kSmallCount) * pool::kRecordBytes;
      if (rng.below(8) < density) fuzzRecord(ram, at, rng, timeStep, floorHeight);
      else putFloat(ram, at + 0x20, 0.0f);
    }
    auto ours = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
    const std::uint32_t streamBefore = ours->words.randomFirst;
    kamata::sim::forEachParticle(ours->particles, [&](kamata::sim::ParticleRecord& p) { aged += p.remaining > 0.0f; });
    const auto before = std::make_unique<kamata::sim::ParticlePool>(ours->particles);
    bool refusedHere = false;
    try {
      kamata::sim::stepParticles(*ours, *data);
    } catch (const kamata::sim::SimFault&) {
      refusedHere = true;
      ++refused;
    }
    if (refusedHere) continue;

    machine.callFunction(0x2090B8u, {});
    const auto reference = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
    ++compared;
    streamMoved += reference->words.randomFirst != streamBefore;
    const bool samePool = std::memcmp(&reference->particles, &ours->particles, sizeof reference->particles) == 0;
    const bool sameStream = reference->words.randomFirst == ours->words.randomFirst;
    if (!samePool) ++poolDiffs;
    if (!sameStream) ++streamDiffs;
    if ((!samePool || !sameStream) && printed++ < 3) {
      std::printf("iteration %u (seed %llu): %s%s\n", n, static_cast<unsigned long long>(seed), samePool ? "" : "the pool differs ", sameStream ? "" : "the stream differs");
      unsigned shown = 0;
      kamata::v1::walkParticleDifferences(ours->particles, reference->particles, [&](const char* ring, std::size_t index, const char* field, const std::uint8_t* a, const std::uint8_t* b, std::size_t bytes) {
        if (shown++ >= 6) return;
        if (shown == 1) {
          const kamata::sim::ParticleRecord& b = std::string(ring) == "small" ? before->small[index] : before->large[index];
          std::printf("  first: before phase %d kind %d remaining %g duration %g atRelease %g alpha %u owner %u position %g %g %g %g velocity %g %g %g %g\n", b.phase, b.kind, b.remaining, b.duration, b.atRelease, b.alpha, b.owner,
                      b.position.x, b.position.y, b.position.z, b.position.w, b.velocity.x, b.velocity.y, b.velocity.z, b.velocity.w);
        }
        std::printf("  %s %zu %s: port", ring, index, field);
        for (std::size_t k = 0; k < bytes; ++k) std::printf(" %02X", a[k]);
        std::printf(" generated");
        for (std::size_t k = 0; k < bytes; ++k) std::printf(" %02X", b[k]);
        std::printf("\n");
      });
    }
  }
  std::printf("%u runs compared (%u refused by the port, %llu live particles in all, the stream moved in %llu runs): %u with a different pool, %u with a different stream, %u violations\n", compared, refused,
              static_cast<unsigned long long>(aged), static_cast<unsigned long long>(streamMoved), poolDiffs, streamDiffs, machine.violations().count);
  return (poolDiffs != 0 || streamDiffs != 0 || machine.violations().count != 0 || compared == 0) ? 1 : 0;
}
