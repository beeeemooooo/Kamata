// V0 for the palette-sweep gauges (src/assets/hud/hud_sweep.h, docs/formats/HUD.md 7): the generated `0x251E78` against `assets::hudSweepOf`, over a real image whose revs, kind and node bits are fuzzed.
// The generated function runs on the machine of the oracle's entry snapshot with a recorder in place of every callee: the state calls (`0x2581B8`, `0x258080`), the sprite (`0x252CC0`) and the uploads
// (`0x21F980`). The list of recorded calls, in order, is compared with the list HUD.md 7 gives for the kind and revs: the standard blend and the HUD's test, the sprite `0xE1 + s1` (colour
// `0x80808080`, at the origin), the additive blend, the alpha test less or equal to `s0`, the lit car's panel file and the tachometer file's. Any other call (the needle path's `0x258CD8`) is a difference.
//
//   v0_hud_sweep <tree.kotr> [--iterations N] [--seed S]
//
// Skipped (77) without the snapshot. Fuzzed: the twelve sweep kinds, the revs (around every stage's limit, the whole range of an engine, and any 32-bit pattern) and the car's node bits.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "assets/hud/hud_sweep.h"
#include "oracle_import/oracle_tree.h"
#include "tree_machine.h"
#include "v0.h"

extern "C++" {
void sub_00251E78_0x251e78(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);

// The generated function names its callees in a branch it takes only when the registry lacks one; every one is registered below, so these only satisfy the linker.
#define KAMATA_SWEEP_LINK_STUB(name)   void name(std::uint8_t*, R5900Context*, PS2Runtime*) { std::abort(); }
KAMATA_SWEEP_LINK_STUB(sub_0021F980_0x21f980)
KAMATA_SWEEP_LINK_STUB(sub_00252CC0_0x252cc0)
KAMATA_SWEEP_LINK_STUB(sub_00258080_0x258080)
KAMATA_SWEEP_LINK_STUB(sub_002581B8_0x2581b8)
KAMATA_SWEEP_LINK_STUB(sub_00258CD8_0x258cd8)
#undef KAMATA_SWEEP_LINK_STUB
}

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;
using kamata::v0::Rng;

constexpr int kExitSkip = 77;

constexpr std::uint32_t kRecordA = 0x335020, kRecordB = 0x335028, kNodeBits = 0x1DB36FC;   // the HUD records' pointers and the first car's node bits
constexpr std::uint32_t kRevs = 0x10, kLitFile = 0x18, kTachometerFile = 0x1C;             // in record A; in record B: the files' packet pointers
constexpr std::uint32_t kSentinelLit = 0xA0000000u, kSentinelTachometer = 0xB0000000u;

// One recorded call: the callee and its declared arguments.
struct Call {
  std::uint32_t function = 0;
  std::array<std::uint32_t, 8> arguments{};
  bool operator==(const Call&) const = default;
};
std::vector<Call> g_log;
unsigned g_unexpected = 0;

void giveBack(R5900Context* ctx) { ctx->pc = GPR_U32(ctx, 31); }
void record(std::uint32_t function, R5900Context* ctx, unsigned count) {
  Call call;
  call.function = function;
  for (unsigned n = 0; n < count; ++n) call.arguments[n] = GPR_U32(ctx, 4 + n);
  g_log.push_back(call);
}
void recordSprite(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  record(0x252CC0u, ctx, 6);
  giveBack(ctx);
}
void recordBlend(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  record(0x2581B8u, ctx, 5);
  giveBack(ctx);
}
void recordTest(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  record(0x258080u, ctx, 8);
  giveBack(ctx);
}
// 0x21F980(cursor, base, packet): hands the cursor back; the packet names the file.
void recordUpload(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  Call call;
  call.function = 0x21F980u;
  call.arguments[0] = GPR_U32(ctx, 6);
  g_log.push_back(call);
  SET_GPR_U32(ctx, 2, GPR_U32(ctx, 4));
  giveBack(ctx);
}
void unexpected(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  ++g_unexpected;
  giveBack(ctx);
}

std::uint32_t get32(std::span<const std::uint8_t> ram, std::uint32_t address) {
  std::uint32_t value = 0;
  std::memcpy(&value, ram.data() + address, 4);
  return value;
}
void put32(std::span<std::uint8_t> ram, std::uint32_t address, std::uint32_t value) { std::memcpy(ram.data() + address, &value, 4); }

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

// The calls HUD.md 7 gives for the kind at the revs.
std::vector<Call> expected(const kamata::assets::HudSweep& sweep, bool lit) {
  std::vector<Call> calls;
  const auto add = [&calls](std::uint32_t function, std::array<std::uint32_t, 8> arguments) { calls.push_back(Call{function, arguments}); };
  add(0x2581B8u, {0, 1, 0, 1, 0, 0, 0, 0});
  add(0x258080u, {1, 6, 0x40, 1, 0, 0, 1, 2});
  add(0x252CC0u, {static_cast<std::uint32_t>(sweep.sprite), 0, 0, 0, 0, 0x80808080u, 0, 0});
  add(0x2581B8u, {0, 2, 2, 1, 0x80, 0, 0, 0});
  add(0x258080u, {1, 3, static_cast<std::uint32_t>(sweep.reference), 0, 0, 0, 0, 0});
  if (lit) add(0x21F980u, {kSentinelLit, 0, 0, 0, 0, 0, 0, 0});
  add(0x21F980u, {kSentinelTachometer, 0, 0, 0, 0, 0, 0, 0});
  return calls;
}

// The revs: any bit pattern, the range of an engine, and the neighbourhood of every stage's limit.
std::int32_t revsWord(Rng& rng) {
  static const std::int32_t limits[] = {1000, 0x1B58, 0xBB8, 0x1F40, 0x2710, 0x1A5E, 0x2134};
  switch (rng.below(6)) {
    case 0: return static_cast<std::int32_t>(rng.u32());
    case 1: return -static_cast<std::int32_t>(rng.below(20000));
    case 2:
    case 3: return limits[rng.below(7)] + static_cast<std::int32_t>(rng.below(5)) - 2;
    default: return static_cast<std::int32_t>(rng.below(16000));
  }
}

}  // namespace

int main(int argc, char** argv) {
  const char* path = nullptr;
  unsigned iterations = 20000;
  std::uint64_t seed = 0x53574545ull;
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

  machine.registerFunction(0x251E78u, &sub_00251E78_0x251e78);
  machine.registerFunction(0x252CC0u, &recordSprite);
  machine.registerFunction(0x2581B8u, &recordBlend);
  machine.registerFunction(0x258080u, &recordTest);
  machine.registerFunction(0x21F980u, &recordUpload);
  machine.registerFunction(0x258CD8u, &unexpected);   // the needle path's draw

  static const std::int32_t kinds[] = {6, 7, 8, 9, 10, 11, 19, 22, 23, 24, 25, 26};
  Rng rng(seed);
  unsigned compared = 0, differing = 0, printed = 0;
  for (unsigned n = 0; n < iterations; ++n) {
    std::memcpy(machine.mutableRam().data(), baseRam.data(), baseRam.size());
    std::memcpy(machine.mutableScratchpad().data(), baseScratch.data(), baseScratch.size());
    auto ram = machine.mutableRam();
    const std::uint32_t a = get32(ram, kRecordA), b = get32(ram, kRecordB);
    const std::int32_t kind = kinds[rng.below(12)];
    const std::int32_t revs = revsWord(rng);
    const bool lit = rng.coin();
    put32(ram, b, static_cast<std::uint32_t>(kind));
    put32(ram, a + kRevs, static_cast<std::uint32_t>(revs));
    put32(ram, b + kLitFile, kSentinelLit);
    put32(ram, b + kTachometerFile, kSentinelTachometer);
    put32(ram, kNodeBits, (get32(ram, kNodeBits) & ~2u) | (lit ? 2u : 0u));

    const auto sweep = kamata::assets::hudSweepOf(kind, revs);
    if (!sweep.ok()) {
      std::printf("ERROR: no sweep for kind %d: %s\n", kind, sweep.error.c_str());
      return 2;
    }
    g_log.clear();
    machine.callFunction(0x251E78u, {0});
    ++compared;
    const std::vector<Call> want = expected(sweep.value, lit);
    if (g_log == want) continue;
    ++differing;
    if (printed++ < 3) {
      std::printf("iteration %u (seed %llu): kind %d revs %d lit %d: %zu calls generated, %zu expected (sprite %d reference %d)\n", n, static_cast<unsigned long long>(seed), kind, revs, lit ? 1 : 0, g_log.size(), want.size(),
                  sweep.value.sprite, sweep.value.reference);
      for (std::size_t k = 0; k < g_log.size() || k < want.size(); ++k) {
        const Call g = k < g_log.size() ? g_log[k] : Call{}, w = k < want.size() ? want[k] : Call{};
        if (!(g == w)) std::printf("  call %zu: generated %x(%x, %x, %x, %x, %x, %x) expected %x(%x, %x, %x, %x, %x, %x)\n", k, g.function, g.arguments[0], g.arguments[1], g.arguments[2], g.arguments[3], g.arguments[4], g.arguments[5], w.function,
                                   w.arguments[0], w.arguments[1], w.arguments[2], w.arguments[3], w.arguments[4], w.arguments[5]);
      }
    }
  }
  std::printf("%u runs compared: %u with different calls, %u calls the port never makes, %u violations\n", compared, differing, g_unexpected, machine.violations().count);
  return (differing != 0 || g_unexpected != 0 || machine.violations().count != 0 || compared == 0) ? 1 : 0;
}
