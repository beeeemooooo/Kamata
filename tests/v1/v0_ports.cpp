// V0 for the ported functions (plan 7.3): each thunk (the port bound to the guest calling convention, tests/v1/thunks)
// against the generated function it replaces, on fuzzed arguments and memory, under the same execution layer. The
// reference and the port are both run on identical memory; the 4 KiB window and the result registers are compared.
//
// Moderate inputs must match bit for bit. Wide and full inputs reach the places where plain float and the original's
// rule differ (Inf, NaN, denormals); their mismatches are counted and the first is shown, not failed: whether such a
// difference matters is the lockstep's question (docs/behaviour/arithmetic.md 6.7). A deliberately wrong port must be
// reported, so the check is known to be able to fail.
//
//   v0_ports [--iterations N] [--shard I/N] [--only ADDRESS] [--trace 0|1]      exit 0 all required checks passed, 1 a failure
//
// --shard I/N runs the ports whose index in the table is I modulo N (ctest runs the N shards in parallel: v0_ports_0 .. v0_ports_7). The seed of a case depends on the port and the
// entry only, never on the shard, so the union of the shards runs exactly the cases of one run without the option; the check that the harness can fail runs in shard 0 only; a shard
// that selects no port fails.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "ps2_log.h"
#include "ports_table.h"
#include "ps2_runtime.h"
#include "thunk.h"
#include "thunks/sound_fields.h"
#include "tree_machine.h"
#include "v0.h"
#include "v0_case.h"
#include "v0_provenance.h"

namespace {

using namespace kamata;
using namespace kamata::v0;
using namespace kamata::v1::v0case;
using kamata::v1::PortEntry;


bool shapeOf(std::uint32_t address, Shape* shape) {
  for (const ShapeProvider provider : {&vectorShape, &arithmeticShape, &carShape, &driverShape, &particlesShape, &soundShape, &raceShape, &carSoundShape, &carEffectShape, &carLoopShape})
    if (provider(address, shape)) return true;
  return false;
}

// The functions that hold more entries than the first: the case of the `index`th of them (counting from 0), run after the first.
bool extraEntryShapeOf(std::uint32_t address, unsigned index, Shape* shape) {
  return carExtraEntryShape(address, index, shape) || raceExtraEntryShape(address, index, shape) || soundExtraEntryShape(address, index, shape) || carEffectExtraEntryShape(address, index, shape);
}

// Everything one side starts from, derived from one seed so both sides get the same.
void prepare(Side& side, const Shape& shape, std::uint64_t seed, Domain domain) {
  Rng rng(seed);
  side.domain = domain;
  side.mem.fill_noise(kWindow, kWindowBytes, rng);
  const auto floatBits = [&] {
    if ((domain != Domain::Moderate && !shape.span_in_every_domain) || shape.moderate_span == 0) return gen_float_bits(rng, domain);
    const std::uint32_t sign = rng.coin() ? 0x80000000u : 0u;
    return sign | ((127u - shape.moderate_span + rng.below(2 * shape.moderate_span + 1)) << 23) | (rng.u32() & 0x007FFFFFu);
  };
  for (std::uint32_t offset = 0; offset < kWindowBytes; offset += 4) side.mem.write32(kWindow + offset, floatBits());
  side.ctx = R5900Context{};
  side.ctx.pc = shape.entry_pc;
  for (const GuestRegion& region : shape.regions)
    if (region.bytes != 0 && region.address != kScratchpadBase) side.mem.fill_noise(region.address, region.bytes, rng);
  side.runtime.setScratchpad(usesScratchpad(shape) ? side.scratchpad.data() : nullptr);  // a case without one still reports access to it
  if (usesScratchpad(shape)) {
    for (std::uint32_t offset = 0; offset < kScratchpadBytes; offset += 4) {
      const std::uint32_t word = floatBits();
      std::memcpy(side.scratchpad.data() + offset, &word, sizeof word);
    }
  }
  for (unsigned i = 0; i < shape.pointer_arguments; ++i) {
    const std::uint32_t slot = rng.below(kSlots);
    SET_GPR_U32(&side.ctx, 4 + i, kWindow + slot * kSlotBytes);
  }
  for (unsigned i = 0; i < shape.float_arguments; ++i) side.ctx.f[12 + i] = f32_from_bits(floatBits());
  SET_GPR_U32(&side.ctx, 31, kReturnAddress);
  SET_GPR_U32(&side.ctx, 29, 0x00200000u);  // a stack for the functions that keep a frame; outside the compared window
  side.ctx.vu0_vf[0] = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f);  // vf0 is the constant (0, 0, 0, 1)
  if (shape.game_constants) {
    // The game's float constants sit in its data, reached through gp: pi, 2 pi, -pi, 2 pi, ten words into the window.
    SET_GPR_U32(&side.ctx, 28, kWindow + kConstantsOffset + 0x7A58u);
    const std::uint32_t pi_words[4] = {0x40490FDBu, 0x40C90FDBu, 0xC0490FDBu, 0x40C90FDBu};
    for (unsigned i = 0; i < 4; ++i) side.mem.write32(kWindow + kConstantsOffset + 4 * i, pi_words[i]);
  }
  if (shape.fixup) shape.fixup(side, rng);
  // The generated function leaves temporaries behind that the port does not touch: the comparison is of the window and the
  // declared result registers only.
}

// A case that never returns names its seed: the harness counts the cases it has started, and a watchdog reports the last one when
// the count stays the same for too long.
std::atomic<std::uint64_t> g_started{0};
std::atomic<std::uint64_t> g_lastSeed{0};
std::atomic<const char*> g_lastPort{""};
std::atomic<const char*> g_phase{""};

void startWatchdog() {
  std::thread([] {
    std::uint64_t seen = ~0ull;
    unsigned still = 0;
    for (;;) {
      std::this_thread::sleep_for(std::chrono::seconds(5));
      const std::uint64_t now = g_started.load();
      still = now == seen ? still + 1 : 0;
      seen = now;
      if (still >= 4) {
        std::printf("HANG: %s did not return in the %s for seed %016llx\n", g_lastPort.load(), g_phase.load(),
                    static_cast<unsigned long long>(g_lastSeed.load()));
        std::fflush(stdout);
        std::_Exit(4);
      }
    }
  }).detach();
}

struct Tally {
  std::uint64_t runs = 0, mismatches = 0, violations = 0, resume_overflows = 0;  // the last: a generated function never returned
  std::string first, first_violation;
};

// The bits of a voice record the generated sound functions write and no record of the simulation holds, left out of the comparison of a region: the first word, the driver's own
// bit of the voice that nothing reads, and the second envelope word's bit 13, which the envelope has no field for (the tone's word keeps it, the voice's is stored clear: D725).
std::uint8_t unheldBits(std::uint32_t address) {
  using namespace kamata::v1::sound_memory;
  if (address < kVoices || address >= kVoices + 48u * kVoiceStride) return 0;
  const std::uint32_t offset = (address - kVoices) % kVoiceStride;
  if (offset < 4u) return 0xFF;
  return offset == kVoiceEnvelope + 3u ? 0x20 : 0;   // the high byte of the second word
}

bool maskedAddress(const Shape& shape, std::uint32_t address) {
  for (unsigned i = 0; i < shape.masked_count; ++i)
    if (shape.masked[i].address <= address && address < shape.masked[i].address + shape.masked[i].bytes) return true;
  return false;
}

// Whether the byte at `at` differs in a way that counts.
bool differsAt(const Side& a, const Side& b, const Shape& shape, std::uint32_t at) {
  return ((a.mem.base()[at] ^ b.mem.base()[at]) & ~unheldBits(at) & 0xFFu) != 0 && !maskedAddress(shape, at);
}

// The window equal outside the masked bytes.
bool equalWindow(const Side& a, const Side& b, const Shape& shape) {
  if (shape.masked_count == 0) return std::memcmp(a.mem.base() + kWindow, b.mem.base() + kWindow, kWindowBytes) == 0;
  for (std::uint32_t at = kWindow; at < kWindow + kWindowBytes; ++at)
    if (differsAt(a, b, shape, at)) return false;
  return true;
}

// A region equal outside the words that no record of the simulation holds.
bool equalRegion(const Side& a, const Side& b, const Shape& shape, const GuestRegion& region) {
  if (std::memcmp(a.mem.base() + region.address, b.mem.base() + region.address, region.bytes) == 0) return true;
  for (std::uint32_t at = region.address; at < region.address + region.bytes; ++at)
    if (differsAt(a, b, shape, at)) return false;
  return true;
}

bool equalResults(const Side& a, const Side& b, const Shape& shape) {
  if (!equalWindow(a, b, shape)) return false;
  for (const GuestRegion& region : shape.regions)
    if (region.bytes != 0 && region.address != kScratchpadBase && !equalRegion(a, b, shape, region)) return false;
  if (usesScratchpad(shape) && a.scratchpad != b.scratchpad) return false;
  for (unsigned n = 0; n < 32; ++n)
    if ((shape.result_float_registers >> n & 1u) != 0 && f32_bits(a.ctx.f[n]) != f32_bits(b.ctx.f[n])) return false;
  for (unsigned n = 0; n < 32; ++n)
    if ((shape.result_gprs >> n & 1u) != 0 && GPR_U32(&a.ctx, n) != GPR_U32(&b.ctx, n)) return false;
  for (unsigned n = 0; n < 32; ++n)
    if ((shape.result_gprs64 >> n & 1u) != 0 && GPR_U64(&a.ctx, n) != GPR_U64(&b.ctx, n)) return false;
  return true;
}

// Where the first word of the window or the extra region differs: the address and the generated and the ported word.
std::string firstMemoryDifference(const Side& generated, const Side& ported, const Shape& shape) {
  const auto wordDiffers = [&](std::uint32_t at) {
    for (std::uint32_t i = 0; i < 4; ++i)
      if (differsAt(generated, ported, shape, at + i)) return true;
    return false;
  };
  const auto scan = [&](std::uint32_t base, std::uint32_t bytes) -> std::string {
    for (std::uint32_t offset = 0; offset < bytes; offset += 4) {
      if (!wordDiffers(base + offset)) continue;
      std::string all;
      unsigned listed = 0;
      for (std::uint32_t at = offset; at < bytes && listed < 4; at += 4) {
        const std::uint32_t gx = generated.mem.read32(base + at), py = ported.mem.read32(base + at);
        if (!wordDiffers(base + at)) continue;
        char text[80];
        std::snprintf(text, sizeof text, " [%08x: generated %08x, ported %08x]", base + at, gx, py);
        all += text;
        ++listed;
      }
      return all;
    }
    return "";
  };
  std::string found = scan(kWindow, kWindowBytes);
  for (const GuestRegion& region : shape.regions)
    if (found.empty() && region.bytes != 0 && region.address != kScratchpadBase) found = scan(region.address, region.bytes);
  for (std::uint32_t offset = 0; found.empty() && usesScratchpad(shape) && offset < kScratchpadBytes; offset += 4) {
    std::uint32_t gx, py;
    std::memcpy(&gx, generated.scratchpad.data() + offset, sizeof gx);
    std::memcpy(&py, ported.scratchpad.data() + offset, sizeof py);
    if (gx == py) continue;
    char text[80];
    std::snprintf(text, sizeof text, " [%08x (scratchpad): generated %08x, ported %08x]", 0x70000000u + offset, gx, py);
    found = text;
  }
  for (unsigned n = 0; found.empty() && n < 32; ++n) {
    if ((shape.result_float_registers >> n & 1u) == 0 || f32_bits(generated.ctx.f[n]) == f32_bits(ported.ctx.f[n])) continue;
    char text[80];
    std::snprintf(text, sizeof text, " [f%u: generated %08x, ported %08x]", n, f32_bits(generated.ctx.f[n]), f32_bits(ported.ctx.f[n]));
    found = text;
  }
  return found;
}

std::string describe(const Side& s) {
  char text[200];
  std::snprintf(text, sizeof text, "a0=%08x a1=%08x a2=%08x f12=%08x f13=%08x", GPR_U32(&s.ctx, 4), GPR_U32(&s.ctx, 5),
                GPR_U32(&s.ctx, 6), f32_bits(s.ctx.f[12]), f32_bits(s.ctx.f[13]));
  return text;
}

bool g_trace = false;  // --trace: print every seed before its run, to find the input of a case that never returns

Tally run(const PortEntry& port, const Shape& shape, Domain domain, std::uint64_t iterations, std::uint64_t seed0,
          v1::Thunk thunk, Side& reference, Side& ported) {
  Tally tally;
  for (std::uint64_t i = 0; i < iterations; ++i) {
    const std::uint64_t seed = seed0 + i * 0x9E3779B97F4A7C15ull;
    g_lastSeed = seed;
    g_lastPort = port.name;
    ++g_started;
    if (g_trace) std::printf("seed %016llx\n", static_cast<unsigned long long>(seed));
    prepare(reference, shape, seed, domain);
    prepare(ported, shape, seed, domain);
    if (g_trace) std::printf("  f12=%08x f13=%08x a0=%08x\n", f32_bits(reference.ctx.f[12]), f32_bits(reference.ctx.f[13]), GPR_U32(&reference.ctx, 4));
    const std::string inputs = describe(reference);
    reference.runtime.violations = {};
    ported.runtime.violations = {};
    g_phase = "generated function";
    port.reference(reference.mem.base(), &reference.ctx, &reference.runtime);
    // A generated function that calls a part of itself returns to the dispatcher with a resume address in pc (formats/ORACLE_TREE.md
    // 1a): continue it, as the tree does, until control reaches the return address the case was started with.
    unsigned resumes = 0;
    for (; resumes < kMaxResumes && reference.ctx.pc != kReturnAddress; ++resumes)
      reference.runtime.lookupFunction(reference.ctx.pc)(reference.mem.base(), &reference.ctx, &reference.runtime);
    if (resumes == kMaxResumes) ++tally.resume_overflows;
    g_phase = "port";
    v1::Call call(ported.mem.base(), &ported.ctx, &ported.runtime);
    thunk(call);
    // A port that ends in a jump to another function (tailCall) may leave the callee's resume address in pc: continue it, as above.
    for (resumes = 0; call.tailCalled() && resumes < kMaxResumes && ported.ctx.pc != kReturnAddress; ++resumes)
      ported.runtime.lookupFunction(ported.ctx.pc)(ported.mem.base(), &ported.ctx, &ported.runtime);
    if (call.tailCalled() && resumes == kMaxResumes) ++tally.resume_overflows;
    ++tally.runs;
    tally.violations += reference.runtime.violations.count + ported.runtime.violations.count;
    if (tally.first_violation.empty() && reference.runtime.violations.count + ported.runtime.violations.count != 0) {
      const RuntimeViolations& v = reference.runtime.violations.count != 0 ? reference.runtime.violations : ported.runtime.violations;
      char text[160];
      std::snprintf(text, sizeof text, "%s at 0x%08x (%s)", v.first_what, v.first_address, reference.runtime.violations.count != 0 ? "generated" : "port");
      tally.first_violation = text;
    }
    if (!equalResults(reference, ported, shape)) {
      if (tally.mismatches++ == 0) {
        char text[400];
        std::snprintf(text, sizeof text, "seed %016llx: %s", static_cast<unsigned long long>(seed), inputs.c_str());
        tally.first = text + firstMemoryDifference(reference, ported, shape);
      }
    }
  }
  return tally;
}

// A port that writes nothing, for the check that the harness can fail.
void wrongThunk(v1::Call& call) {
  (void)call;
}

int g_failed = 0;
void expect(bool ok, const std::string& what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what.c_str());
    ++g_failed;
  }
}

}  // namespace

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);  // a case that never returns must not lose the lines before it
  std::printf("%s", kamata::v0::kProvenance);
  std::uint64_t iterations = 20000;
  std::uint32_t only = 0;  // a function address (hex): run only its case
  unsigned shard = 0, shards = 1;
  for (int i = 1; i + 1 < argc; i += 2)
    if (std::strcmp(argv[i], "--iterations") == 0) iterations = std::strtoull(argv[i + 1], nullptr, 10);
    else if (std::strcmp(argv[i], "--trace") == 0) g_trace = std::strtoul(argv[i + 1], nullptr, 10) != 0;
    else if (std::strcmp(argv[i], "--only") == 0) only = static_cast<std::uint32_t>(std::strtoul(argv[i + 1], nullptr, 16));
    else if (std::strcmp(argv[i], "--shard") == 0) {
      char* end = nullptr;
      shard = static_cast<unsigned>(std::strtoul(argv[i + 1], &end, 10));
      shards = *end == '/' ? static_cast<unsigned>(std::strtoul(end + 1, nullptr, 10)) : 0;
      if (shards == 0 || shard >= shards) {
        std::printf("--shard wants I/N with I < N, got %s\n", argv[i + 1]);
        return 2;
      }
    }

  startWatchdog();
  Side reference, ported;
  v1::registerTree(reference.runtime);  // a function that calls another goes through the table, as in the tree
  v1::registerTree(ported.runtime);     // a port that ends in a jump to another function (tailCall) reaches the generated one; a port that
                                        // called an unported function would reach it silently too, none does (they are inlined)
  unsigned selected = 0;
  for (unsigned p = 0; p < v1::kPortCount; ++p) {
    const PortEntry& port = v1::kPorts[p];
    if (only != 0 && port.address != only) continue;
    if (p % shards != shard) continue;
    ++selected;
    Shape shape;
    if (!shapeOf(port.address, &shape)) {
      expect(false, std::string(port.name) + " has a thunk and no V0 shape");
      continue;
    }
    if (shape.v1_only_reason != nullptr) {
      std::printf("%-26s no V0 case: %s\n", port.name, shape.v1_only_reason);
      continue;
    }
    std::vector<Shape> entries{shape};
    for (unsigned index = 0; index < kMaxExtraEntries; ++index) {
      Shape extra;
      if (!extraEntryShapeOf(port.address, index, &extra)) break;
      entries.push_back(extra);
    }
    {
      Shape beyond;
      expect(!extraEntryShapeOf(port.address, kMaxExtraEntries, &beyond), std::string(port.name) + ": a provider answers for more extra entries than the harness runs");
    }
    for (std::size_t n = 0; n < entries.size(); ++n) {
      const Shape* current = &entries[n];
      char entryName[16] = "";
      if (n != 0) std::snprintf(entryName, sizeof entryName, "+%X", current->entry_pc);
      const std::string name = std::string(port.name) + entryName;
      for (Domain d : {Domain::Moderate, Domain::Wide, Domain::Full}) {
        const Tally t = run(port, *current, d, iterations, 0x1000 + port.address + current->entry_pc, port.thunk, reference, ported);
        const char* label = d == Domain::Moderate ? "moderate" : d == Domain::Wide ? "wide" : "full";
        std::printf("%-26s %-8s %7llu runs, %6llu differ, %llu violations%s%s\n", name.c_str(), label,
                    static_cast<unsigned long long>(t.runs), static_cast<unsigned long long>(t.mismatches),
                    static_cast<unsigned long long>(t.violations), t.first.empty() ? "" : "; first: ", t.first.c_str());
        if (!t.first_violation.empty()) std::printf("   violation: %s\n", t.first_violation.c_str());
        std::fflush(stdout);
        expect(t.resume_overflows == 0, name + ": a function did not return after " + std::to_string(kMaxResumes) + " resumes");
      if (d == Domain::Moderate) expect(t.mismatches == 0, name + ": moderate inputs must match exactly");
        if (d == Domain::Moderate || !current->violations_beyond_moderate)
          expect(t.violations == 0, name + ": the layer counted violations");
      }
    }
  }
  if (only == 0) expect(selected > 0, "shard " + std::to_string(shard) + "/" + std::to_string(shards) + " selected no port");
  // The harness can fail: a thunk that does nothing is reported on the first port with a memory result (in shard 0 only).
  for (unsigned p = 0; shard == 0 && p < v1::kPortCount; ++p) {
    Shape shape;
    if (!shapeOf(v1::kPorts[p].address, &shape) || shape.pointer_arguments == 0) continue;
    const Tally t = run(v1::kPorts[p], shape, Domain::Moderate, 200, 77, &wrongThunk, reference, ported);
    std::printf("%-26s a thunk that writes nothing: %llu of %llu runs reported\n", v1::kPorts[p].name,
                static_cast<unsigned long long>(t.mismatches), static_cast<unsigned long long>(t.runs));
    expect(t.mismatches > 100, "the harness reports a port that writes nothing");
    break;
  }
  std::printf(g_failed ? "%d check(s) failed\n" : "all V0 port checks passed\n", g_failed);
  return g_failed ? 1 : 0;
}
