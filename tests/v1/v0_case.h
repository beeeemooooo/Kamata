#pragma once
// The support of the V0 cases (v0_cases/v0_case_*.cpp) and of the harness (v0_ports.cpp): the memory window the cases build their records
// in, the shape of a ported function in the generated calling convention, the two sides (generated and ported) a case is run on.
#include <array>
#include <cstdint>
#include <cstring>

#include "ps2_runtime.h"
#include "v0.h"

namespace kamata::v1::v0case {

using kamata::v0::Domain;
using kamata::v0::GuestMem;
using kamata::v0::Rng;
using kamata::v0::f32_bits;
using kamata::v0::f32_from_bits;
using kamata::v0::gen_float_bits;



inline constexpr std::uint32_t kWindow = 0x00100000u;
inline constexpr std::uint32_t kWindowBytes = 0x4000u;
inline constexpr std::uint32_t kRecord = kWindow + 0x800u;    // a record the kernels read at offsets up to 0xE00
inline constexpr std::uint32_t kPointee = kWindow + 0x2800u;  // what a pointer inside the record points at
inline constexpr std::uint32_t kGlobals = kWindow + 0x7C00u;  // gp for the kernels: globals sit below it, inside the window
inline constexpr std::uint32_t kSlotBytes = 16u;
inline constexpr std::uint32_t kReturnAddress = 0x2045F0u;  // where a case returns to
inline constexpr unsigned kMaxResumes = 64;
inline constexpr std::uint32_t kConstantsOffset = 0x800u;  // where the constants are put, above the 512 bytes the pointers use
inline constexpr std::uint32_t kSlots = 32u;  // pointer arguments land on 16-byte slots of the first 512 bytes, so they overlap

struct Side;
using Fixup = void (*)(Side&, Rng&);

// A region of guest memory outside the window that a function writes.
struct GuestRegion {
  std::uint32_t address = 0, bytes = 0;
};
inline constexpr unsigned kMaxRegions = 5;
inline constexpr std::uint32_t kScratchpadBase = 0x70000000u;

// Bytes of the window the function writes and the port does not (the words of the original that no record of the simulation holds): not compared.
struct MaskedRange {
  std::uint32_t address, bytes;
};

// What a ported function takes and gives, in the terms of the generated calling convention.
struct Shape {
  unsigned pointer_arguments;  // a0, a1, ... are guest addresses into the window
  unsigned float_arguments;    // f12, f13, ...
  unsigned result_float_registers;  // bit n: f[n] is compared after the call
  bool game_constants;         // reads the game's pi constants through gp
  Fixup fixup;                 // after the arguments are set: pointers inside records, integers that must be small
  unsigned moderate_span;      // moderate floats are 2^-span to 2^span; 0: the harness default (2^-40 to 2^40). A kernel
                               // that chains many operations needs a span at which none of them can overflow
  unsigned result_gprs = 0;    // bit n: the low 32 bits of general register n are compared after the call
  unsigned result_gprs64 = 0;  // bit n: all 64 bits of general register n are compared
  bool span_in_every_domain = false;  // the span also bounds wide and full inputs: the original loops for a huge argument
  bool violations_beyond_moderate = false;  // wide and full inputs reach a path the layer reports (the kernels' own traps: a
                                            // range the port does not cover); counted, not required to be zero. Moderate inputs never may
  std::uint32_t entry_pc = 0;        // the function is entered here (a generated function with several entries switches on it)
  std::array<GuestRegion, kMaxRegions> regions{};  // the other regions the function writes, outside the window (unused ones have no bytes); filled with noise and compared.
                                              // The one at kScratchpadBase is the scratchpad the function reads and writes (`kScratchpad`)
  const char* v1_only_reason = nullptr;  // no V0 case: why (a function that sequences others and needs all their records at once); V1 covers it
  const MaskedRange* masked = nullptr;   // bytes of the window left out of the comparison
  unsigned masked_count = 0;
};

inline constexpr std::uint32_t kScratchpadBytes = 0x4000u;
inline constexpr GuestRegion kScratchpad{kScratchpadBase, kScratchpadBytes};

inline bool usesScratchpad(const Shape& shape) {
  for (const GuestRegion& region : shape.regions)
    if (region.address == kScratchpadBase && region.bytes != 0) return true;
  return false;
}
inline constexpr unsigned kMaxExtraEntries = 4;  // a generated function holds at most this many entries beyond its first

struct Side {
  GuestMem mem;
  PS2Runtime runtime;
  R5900Context ctx;
  std::array<std::uint8_t, kScratchpadBytes> scratchpad{};
  Domain domain = Domain::Moderate;  // the domain of the inputs being built: a fixup that must keep a function clear of overflow reads it
};

inline void writeScratchpad32(Side& side, std::uint32_t offset, std::uint32_t bits) { std::memcpy(side.scratchpad.data() + offset, &bits, sizeof bits); }

inline void setGlobal(Side& side, std::int32_t from_gp, std::uint32_t bits) {
  side.mem.write32(GPR_U32(&side.ctx, 28) + static_cast<std::uint32_t>(from_gp), bits);
}

// One byte of guest memory set without touching its neighbours (the memory is written a word at a time).
inline void writeByte(Side& side, std::uint32_t address, std::uint32_t value) {
  const std::uint32_t word = address & ~3u, shift = 8 * (address & 3u);
  side.mem.write32(word, (side.mem.read32(word) & ~(0xFFu << shift)) | ((value & 0xFFu) << shift));
}

// A float with an exponent within 2^-span .. 2^span and random mantissa and sign.
inline std::uint32_t moderateBits(Rng& rng, unsigned span) {
  const std::uint32_t sign = rng.coin() ? 0x80000000u : 0u;  // each draw is its own statement: the order of evaluation is fixed
  const std::uint32_t exponent = 127u - span + rng.below(2 * span + 1);
  return sign | (exponent << 23) | (rng.u32() & 0x007FFFFFu);
}

// A car the cases build in the window: its fields up to +0xEC8 stay inside it.
inline constexpr std::uint32_t kCar = kWindow + 0x2000u;

// Fixtures the cases of other subjects build on: the game's angle constants (gp - 0x7A58), and the car, course and nodes of the aim at a node
// (0x211060: a0 the car, a1 a node offset), which a car's steering stages ask for.
void angleConstantsFixup(Side& side);
void nodeAimCarFixup(Side& side, Rng& rng);

// The fixtures the cars sound builds on (v0_case_sound.cpp): the sound tables of the voice API (voices, groups, ramps, the pan weights, the generator state, the voices owners)
// and a handle word at an address that holds a voice (or not), plays (or not) and is its owner (or not).
inline constexpr std::uint32_t kSoundVoiceCount = 48u;
void soundWorldFixup(Side& side, Rng& rng);
void soundHandleFixup(Side& side, Rng& rng, std::uint32_t handle, std::uint32_t voice, bool holds, bool playing, bool owned);

using ShapeProvider = bool (*)(std::uint32_t, Shape*);

// The providers: each answers for the addresses of its group.
bool vectorShape(std::uint32_t address, Shape* shape);
bool arithmeticShape(std::uint32_t address, Shape* shape);
bool carShape(std::uint32_t address, Shape* shape);
bool carExtraEntryShape(std::uint32_t address, unsigned index, Shape* shape);
bool driverShape(std::uint32_t address, Shape* shape);
bool particlesShape(std::uint32_t address, Shape* shape);
bool soundShape(std::uint32_t address, Shape* shape);
bool soundExtraEntryShape(std::uint32_t address, unsigned index, Shape* shape);
bool raceShape(std::uint32_t address, Shape* shape);
bool carSoundShape(std::uint32_t address, Shape* shape);
bool carEffectShape(std::uint32_t address, Shape* shape);
bool carLoopShape(std::uint32_t address, Shape* shape);
bool carEffectExtraEntryShape(std::uint32_t address, unsigned index, Shape* shape);
bool raceExtraEntryShape(std::uint32_t address, unsigned index, Shape* shape);

}  // namespace kamata::v1::v0case
