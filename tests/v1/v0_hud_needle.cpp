// V0 for the tachometer pointer's angle (src/render/hud/needle_angle.h, docs/behaviour/hud.md 5): the generated `0x251E78` against `render::hud::needleAngle` over a real image whose
// needle words are fuzzed. The generated function runs on the machine of the oracle's entry snapshot with a recorder in place of every callee that draws; the one that
// matters is `0x258CD8`, which receives the matrix the function builds in the scratch record at `*(0x335030)`: the angle is its word 2, the hub (the file's first row, as the loader
// copied it) words 4 to 7, and the third argument says which colour set of the pointer is lit (`0x1010`) or not (`0x10`). Compared: the angle word bit for bit, the hub words, the
// rest of the matrix zero and the colour-set argument against the car's node bits.
//
//   v0_hud_needle <tree.kotr> [--iterations N] [--seed S] [--full]
//
// Exact in the default domain; `--full` adds any bit pattern for the slopes and only counts what differs (exit status 0 still needs no other difference). Skipped (77) without the snapshot. Only the first branch of the original (the HUD kinds 0 to 5 and the others that turn a pointer) is exercised: the other kinds sweep a palette (not
// expressible in the 2D layer, docs/behaviour/hud.md 5).
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "assets/hud/needle_file.h"
#include "oracle_import/oracle_tree.h"
#include "render/hud/needle_angle.h"
#include "tree_machine.h"
#include "v0.h"

extern "C++" {
void sub_00251E78_0x251e78(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);

// The generated function names its callees in a branch it takes only when the registry lacks one; every one is registered below, so these only satisfy the linker.
#define KAMATA_NEEDLE_LINK_STUB(name)   void name(std::uint8_t*, R5900Context*, PS2Runtime*) { std::abort(); }
KAMATA_NEEDLE_LINK_STUB(sub_0021F980_0x21f980)
KAMATA_NEEDLE_LINK_STUB(sub_00252CC0_0x252cc0)
KAMATA_NEEDLE_LINK_STUB(sub_00258080_0x258080)
KAMATA_NEEDLE_LINK_STUB(sub_002581B8_0x2581b8)
KAMATA_NEEDLE_LINK_STUB(sub_00258CD8_0x258cd8)
#undef KAMATA_NEEDLE_LINK_STUB
}

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;
using kamata::v0::Rng;

constexpr int kExitSkip = 77;

// Where the original keeps the pointer's words: the per-player record pointers (gp - 0x5650, 0x5648, 0x5658), the matrix scratch pointer (gp - 0x5640) and the car's node bits.
constexpr std::uint32_t kRecordA = 0x335020, kRecordB = 0x335028, kRecordC = 0x335018, kMatrixPointer = 0x335030, kNodeBits = 0x1DB36FC;
constexpr std::uint32_t kRevs = 0x10;        // in record A
constexpr std::uint32_t kThresholds = 0x10;  // in record C: two u16
constexpr std::uint32_t kSlopes = 0x18;      // in record C: the slopes above, in the middle and below

kamata::v1::TreeMachine* g_machine = nullptr;

struct Seen {
  bool called = false;
  std::uint32_t colourSet = 0;
  std::uint32_t matrix[12] = {};
};
Seen g_seen;
unsigned g_unexpected = 0;

void giveBack(R5900Context* ctx) { ctx->pc = GPR_U32(ctx, 31); }

std::uint32_t get32(std::span<const std::uint8_t> ram, std::uint32_t address) {
  std::uint32_t value = 0;
  std::memcpy(&value, ram.data() + address, 4);
  return value;
}
void put32(std::span<std::uint8_t> ram, std::uint32_t address, std::uint32_t value) { std::memcpy(ram.data() + address, &value, 4); }

void recordDraw(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  const auto ram = g_machine->ram();
  const std::uint32_t matrix = get32(ram, kMatrixPointer);
  g_seen.called = true;
  g_seen.colourSet = GPR_U32(ctx, 6);
  for (std::uint32_t i = 0; i < 12; ++i) g_seen.matrix[i] = get32(ram, matrix + 4 * i);
  giveBack(ctx);
}
void unexpected(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  ++g_unexpected;
  giveBack(ctx);
}

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

// The revs the HUD's record can hold (a truncated float, so any int, but mostly an engine's): the ends, the thresholds' neighbours and a plain value.
std::int32_t revsWord(Rng& rng, std::uint32_t low, std::uint32_t high) {
  switch (rng.below(8)) {
    case 0: return static_cast<std::int32_t>(rng.u32());
    case 1: return static_cast<std::int32_t>(low) + static_cast<std::int32_t>(rng.below(5)) - 2;
    case 2: return static_cast<std::int32_t>(high) + static_cast<std::int32_t>(rng.below(5)) - 2;
    case 3: return -static_cast<std::int32_t>(rng.below(20000));
    default: return static_cast<std::int32_t>(rng.below(20000));
  }
}

// A slope: the file's own kind of value (small, either sign, zero). The full domain adds any bit pattern, where the original's float unit differs from plain float (overflow clamped to
// the largest float, NaN and infinity read as large numbers, underflow flushed): counted, not exact.
std::uint32_t slopeWord(Rng& rng, bool full) {
  switch (rng.below(full ? 6 : 5) + (full ? 0 : 1)) {
    case 0: return rng.u32();  // any pattern
    case 1: return 0;
    case 2: return std::bit_cast<std::uint32_t>(-static_cast<float>(rng.below(1000)) / 1.0e6f);
    default: return std::bit_cast<std::uint32_t>(static_cast<float>(rng.below(2000)) / 1.0e6f);
  }
}

}  // namespace

int main(int argc, char** argv) {
  const char* path = nullptr;
  unsigned iterations = 20000;
  std::uint64_t seed = 0x4E454544ull;
  bool full = false;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--iterations") == 0 && i + 1 < argc) iterations = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--full") == 0) full = true;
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
  g_machine = &machine;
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

  machine.registerFunction(0x251E78u, &sub_00251E78_0x251e78);
  machine.registerFunction(0x258CD8u, &recordDraw);
  for (const std::uint32_t address : {0x21F980u, 0x252CC0u, 0x258080u, 0x2581B8u}) machine.registerFunction(address, &unexpected);

  Rng rng(seed);
  unsigned compared = 0, clamped = 0, angleDiffs = 0, hubDiffs = 0, restDiffs = 0, setDiffs = 0, printed = 0;
  for (unsigned n = 0; n < iterations; ++n) {
    std::memcpy(machine.mutableRam().data(), baseRam.data(), baseRam.size());
    std::memcpy(machine.mutableScratchpad().data(), baseScratch.data(), baseScratch.size());
    auto ram = machine.mutableRam();
    const std::uint32_t a = get32(ram, kRecordA), b = get32(ram, kRecordB), c = get32(ram, kRecordC);
    static const std::uint32_t kinds[] = {0, 1, 2, 3, 4, 5, 0xC, 0xD, 0xE, 0xF, 0x10, 0x11, 0x12, 0x14, 0x15};
    put32(ram, b, kinds[rng.below(15)]);
    const std::uint32_t low = rng.below(3) == 0 ? rng.below(0x10000) : 1000 + rng.below(3000);
    const std::uint32_t high = rng.below(3) == 0 ? rng.below(0x10000) : 6000 + rng.below(4000);
    put32(ram, c + kThresholds, low | high << 16);
    for (std::uint32_t k = 0; k < 3; ++k) put32(ram, c + kSlopes + 4 * k, slopeWord(rng, full));
    for (std::uint32_t k = 0; k < 4; ++k) put32(ram, c + 4 * k, std::bit_cast<std::uint32_t>(static_cast<float>(rng.below(1000))));
    const std::int32_t revs = revsWord(rng, low, high);
    put32(ram, a + kRevs, static_cast<std::uint32_t>(revs));
    put32(ram, kNodeBits, rng.u32());

    kamata::assets::HudNeedleRule needle;
    needle.low = static_cast<std::uint16_t>(low);
    needle.high = static_cast<std::uint16_t>(high);
    needle.slopeAbove = std::bit_cast<float>(get32(ram, c + kSlopes));
    needle.slopeMiddle = std::bit_cast<float>(get32(ram, c + kSlopes + 4));
    needle.slopeBelow = std::bit_cast<float>(get32(ram, c + kSlopes + 8));
    const float ours = kamata::render::hud::needleAngle(needle, revs);

    g_seen = Seen{};
    machine.callFunction(0x251E78u, {0});
    ++compared;
    // Plain float gives an infinity where the original's float unit clamps an overflow to the largest float (docs/behaviour/arithmetic.md): the one difference allowed, counted.
    const std::uint32_t oursBits = std::bit_cast<std::uint32_t>(ours);
    const bool clampedHere = g_seen.called && (oursBits & 0x7FFFFFFFu) == 0x7F800000u && g_seen.matrix[2] == ((oursBits & 0x80000000u) | 0x7F7FFFFFu);
    if (clampedHere) ++clamped;
    const bool sameAngle = g_seen.called && (g_seen.matrix[2] == oursBits || clampedHere);
    bool sameHub = g_seen.called;
    for (std::uint32_t k = 0; k < 4; ++k) sameHub = sameHub && g_seen.matrix[4 + k] == get32(machine.ram(), c + 4 * k);
    bool sameRest = g_seen.called;
    for (const std::uint32_t k : {0u, 1u, 3u, 8u, 9u, 10u, 11u}) sameRest = sameRest && g_seen.matrix[k] == 0;
    const bool sameSet = g_seen.called && g_seen.colourSet == ((get32(machine.ram(), kNodeBits) & 2u) != 0 ? 0x1010u : 0x10u);
    if (!sameAngle) ++angleDiffs;
    if (!sameHub) ++hubDiffs;
    if (!sameRest) ++restDiffs;
    if (!sameSet) ++setDiffs;
    if ((!sameAngle || !sameHub || !sameRest || !sameSet) && printed++ < 3) {
      std::printf("iteration %u (seed %llu): revs %d low %u high %u: generated angle %08x port %08x, hub %s, rest %s, colour set %s (%x)\n", n, static_cast<unsigned long long>(seed), revs, low, high,
                  g_seen.matrix[2], std::bit_cast<std::uint32_t>(ours), sameHub ? "same" : "DIFFERS", sameRest ? "zero" : "NOT ZERO", sameSet ? "same" : "DIFFERS", g_seen.colourSet);
    }
  }
  std::printf("%u runs compared (%u of them an overflow the original clamps): %u with a different angle, %u with a different hub, %u with a matrix word not zero, %u with a different colour set, %u calls the port never makes, %u violations\n",
              compared, clamped, angleDiffs, hubDiffs, restDiffs, setDiffs, g_unexpected, machine.violations().count);
  return ((!full && angleDiffs != 0) || hubDiffs != 0 || restDiffs != 0 || setDiffs != 0 || g_unexpected != 0 || machine.violations().count != 0 || compared == 0) ? 1 : 0;
}
