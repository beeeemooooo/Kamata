// V0 for the demo camera's record step (docs/ledger/demo-ledger.tsv; docs/behaviour/demo-camera.md): Fukami's generated functions of the demo camera's records, compiled in place under Kamata's own
// execution layer, run beside the ports on fuzzed inputs, memory byte for byte. Three cases: where the car stands in an entry's node range (0x241E10: the range test with its wrap, the margin and both
// directions), the binary search of a section's entries (0x241C70) and one tick of a record (0x2418E0 with 0x241820, 0x2418A0, 0x241D38 and 0x242540: picking in the section of the view and the lap, the
// start of a moving shot, its counter and eased parameter). The whole driver 0x2413D8 is not run here (its callees draw); `v4_demo_camera_lockstep` compares it with the oracle over the first demo.
// Moderate inputs must be exact; wide and full ones are counted, as in every V0 of the project.
//
//   demo_v0 [--iterations N] [--explain]
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "ps2_runtime_macros.h"  // Kamata's layer, tests/v0/ee

#include "camera_memory.h"
#include "sim/demo_camera.h"
#include "v0.h"
#include "v0_provenance.h"

void sub_002418E0_0x2418e0(uint8_t*, R5900Context*, PS2Runtime*);
void sub_00241C70_0x241c70(uint8_t*, R5900Context*, PS2Runtime*);
void sub_00241E10_0x241e10(uint8_t*, R5900Context*, PS2Runtime*);

namespace kamata::v4 {
void registerDemoFunctions(PS2Runtime& runtime);  // the generated registry (CMake): the addresses a function resumes at
}

namespace {

using namespace kamata;
using namespace kamata::v0;
namespace cm = kamata::v4::camera_memory;

constexpr std::uint32_t kCar = 0x1DB2AB0, kCarBytes = 0xEE0;
constexpr std::uint32_t kStack = 0x1F80000, kReturnAddress = 0x2413E0;
constexpr std::uint32_t kSectionBase = 0x1E70000, kSectionStride = 0x1000, kShotOffset = 0x400, kShotStride = 0x80;   // section s (1 to 3) at base + stride * s: header, entries, then shots
constexpr std::uint32_t kRecord = 0x1E7F000, kTable = 0x1E7F100, kResult = 0x1E7F200;
constexpr std::uint32_t kNodeCountWord = cm::kGlobalPointer - 0x592C, kDefaultSpanWord = 0x33325C, kTickScaleWord = 0x333260;
constexpr unsigned kMaxResumes = 64, kMaxEntries = 5;

inline std::uint32_t f32_to_bits(float f) { std::uint32_t u; std::memcpy(&u, &f, sizeof u); return u; }

struct In {
  std::array<std::uint32_t, 128> f{};   // the fuzzed words, as bits; each case says what each is
  std::uint32_t flags = 0;
};

PS2Runtime g_runtime;
std::array<std::uint8_t, 0x4000> g_scratchpad{};

In makeInput(Rng& r, Domain d) {
  In in;
  for (std::uint32_t i = 0; i < in.f.size(); ++i) in.f[i] = gen_float_bits(r, d);
  in.flags = r.u32();
  return in;
}

// Integers and floats drawn so that the branches are reached: nodes within the course, fractions in 0 to 1 and margins of a few nodes, half the time; the fuzzed float otherwise.
std::int32_t nodeCountOf(const In& in) { return 1 + static_cast<std::int32_t>(in.flags % 60); }
std::int32_t nodeOf(std::uint32_t bits, std::int32_t nodeCount) { return static_cast<std::int32_t>((bits >> 4) % static_cast<std::uint32_t>(nodeCount)); }
float fractionOf(std::uint32_t bits, std::uint32_t pick) { return pick & 1 ? static_cast<float>(bits & 0xFFFFu) / 65536.0f : f32_from_bits(bits); }
float marginOf(std::uint32_t bits, std::uint32_t pick) { return pick & 1 ? static_cast<float>(bits & 0xFFu) / 16.0f : f32_from_bits(bits); }
bool reverseOf(const In& in) { return (in.flags >> 30 & 1) != 0; }

void prepareNoise(GuestMem& m, std::uint64_t seed) {
  Rng noise(seed);
  m.fill_noise(kCar, kCarBytes, noise);
  m.fill_noise(kStack - 0x400, 0x400, noise);
  m.fill_noise(kRecord, 0x300, noise);
  std::memset(g_scratchpad.data(), 0, g_scratchpad.size());
}

// Runs the generated function: the arguments in a0 to a3 and t0, the floats in f12 and f13, a return address that ends the case, and the resumes a function that calls a part of itself leaves in pc.
std::uint32_t runGenerated(GuestMem& m, void (*function)(uint8_t*, R5900Context*, PS2Runtime*), std::array<std::uint32_t, 5> args, float f12, float f13) {
  R5900Context ctx;
  ctx.vu0_vf[0] = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f);  // vf0 is the constant (0, 0, 0, 1)
  SET_GPR_U32(&ctx, 4, args[0]);
  SET_GPR_U32(&ctx, 5, args[1]);
  SET_GPR_U32(&ctx, 6, args[2]);
  SET_GPR_U32(&ctx, 7, args[3]);
  SET_GPR_U32(&ctx, 8, args[4]);
  SET_GPR_U32(&ctx, 28, cm::kGlobalPointer);
  SET_GPR_U32(&ctx, 29, kStack);
  SET_GPR_U32(&ctx, 31, kReturnAddress);
  ctx.f[12] = f12;
  ctx.f[13] = f13;
  function(m.base(), &ctx, &g_runtime);
  for (unsigned resumes = 0; resumes < kMaxResumes && ctx.pc != kReturnAddress; ++resumes) g_runtime.lookupFunction(ctx.pc)(m.base(), &ctx, &g_runtime);
  return GPR_U32(&ctx, 2);
}

struct Subject {
  const char* name;
  void (*prepare)(GuestMem&, const In&);   // the case's own words, written on both sides
  void (*reference)(GuestMem&, const In&);
  void (*port)(GuestMem&, const In&);
  std::array<Region, 2> regions;
  unsigned regionCount;
};

Case<In, std::uint32_t> makeCase(const Subject& s) {
  Case<In, std::uint32_t> c;
  c.name = s.name;
  for (unsigned i = 0; i < s.regionCount; ++i) c.regions.push_back(s.regions[i]);
  c.make_input = makeInput;
  c.prepare = [s](GuestMem& m, const In& in, std::uint64_t seed) {
    prepareNoise(m, seed);
    s.prepare(m, in);
  };
  c.reference = [s](GuestMem& m, const In& in) {
    s.reference(m, in);
    return 0u;
  };
  c.port = [s](GuestMem& m, const In& in) {
    s.port(m, in);
    return 0u;
  };
  c.out_equal = [](const std::uint32_t& a, const std::uint32_t& b) { return a == b; };
  c.describe_in = [](const In& in) {
    char b[200];
    std::snprintf(b, sizeof b, "flags=%08x f0..5=%08x %08x %08x %08x %08x %08x", in.flags, in.f[0], in.f[1], in.f[2], in.f[3], in.f[4], in.f[5]);
    return std::string(b);
  };
  c.describe_out = [](const std::uint32_t&) { return std::string("-"); };
  c.take_violations = [] {
    const unsigned v = g_runtime.violations.count;
    g_runtime.violations = {};
    return v;
  };
  return c;
}

// ---- 0x241E10: where the car stands in an entry's range ----
// f0: the margin, f1: the fraction; the integers come from the flags and the other words.
struct Range {
  std::int32_t nodeCount, first, last, node;
  float margin, fraction;
  bool reverse;
};
Range rangeOf(const In& in) {
  Range r;
  r.nodeCount = nodeCountOf(in);
  r.first = nodeOf(in.f[2], r.nodeCount);
  r.last = nodeOf(in.f[3], r.nodeCount);
  r.node = nodeOf(in.f[4], r.nodeCount);
  r.margin = marginOf(in.f[0], in.flags >> 8);
  r.fraction = fractionOf(in.f[1], in.flags >> 9);
  r.reverse = reverseOf(in);
  return r;
}
void prepareRange(GuestMem& m, const In&) { m.write32(kResult, 0xDEADBEEFu); }
void referenceRange(GuestMem& m, const In& in) {
  const Range r = rangeOf(in);
  m.write32(kResult, runGenerated(m, sub_00241E10_0x241e10, {static_cast<std::uint32_t>(r.nodeCount), static_cast<std::uint32_t>(r.first), static_cast<std::uint32_t>(r.last), static_cast<std::uint32_t>(r.node), r.reverse ? 1u : 0u},
                                  r.margin, r.fraction));
}
void portRange(GuestMem& m, const In& in) {
  const Range r = rangeOf(in);
  m.write32(kResult, static_cast<std::uint32_t>(sim::demoSpanOf(r.margin, r.fraction, r.nodeCount, r.first, r.last, r.node, r.reverse)));
}

// ---- 0x241C70 and 0x2418E0: the entries of a section and a record ----
// The first words of an entry are fuzzed node numbers; the table holds `count` of them (0 to 5), 16 bytes each: the halfwords, the record's number, the kind and the shot's address.
std::uint32_t entryCountOf(const In& in, std::uint32_t section) { return 1 + (in.flags >> (4 * section)) % kMaxEntries; }   // 1 to 5: a section with no entries is refused by the port, not run
std::uint32_t kindOfEntry(const In& in, std::uint32_t entry) { return in.f[116 + entry % 12] & 3; }
void writeSections(GuestMem& m, const In& in) {
  const std::int32_t nodes = nodeCountOf(in);
  m.write32(kNodeCountWord, static_cast<std::uint32_t>(nodes));
  m.write32(kDefaultSpanWord, in.f[120]);
  m.write32(kTickScaleWord, in.f[121]);
  m.write32(0x1DBFCF0, reverseOf(in) ? 1u : 0u);
  for (std::uint32_t s = 1; s <= 3; ++s) {
    const std::uint32_t section = kSectionBase + kSectionStride * s;
    const std::uint32_t count = entryCountOf(in, s);
    m.write32(section + 8, count);
    m.write32(cm::kDemoSectionPointers + 4 * s, section);
    m.write32(cm::kDemoRecordTables + 4 * s, section + 0x10);
    for (std::uint32_t e = 0; e < kMaxEntries; ++e) {
      const std::uint32_t at = section + 0x10 + 16 * e, shot = section + kShotOffset + kShotStride * e;
      const std::uint32_t first = static_cast<std::uint32_t>(nodeOf(in.f[8 * s + e], nodes)), last = static_cast<std::uint32_t>(nodeOf(in.f[32 + 8 * s + e], nodes));
      m.write32(at, first | last << 16);
      m.write32(at + 4, e);
      m.write32(at + 8, kindOfEntry(in, e + 8 * s));
      m.write32(at + 0xC, shot);
      for (std::uint32_t w = 0; w < kShotStride; w += 4) m.write32(shot + w, 0);
      const float margin = marginOf(in.f[64 + 8 * s + e], in.flags >> (10 + e));
      m.write32(shot + 8, f32_to_bits(margin));       // a static shot's hint (kinds 0 and 2)
      m.write32(shot + 0x50, f32_to_bits(margin));    // a moving shot's (kinds 1 and 3)
      m.write32(shot + 0x54, in.flags >> (15 + e) & 1 ? 0u : in.f[96 + e]);   // the span: 0 (the default) half the time
      m.write32(shot + 0x58, in.f[104 + e]);
      m.write32(shot + 0x5C, in.f[110 + e]);
    }
  }
}

sim::DemoPath readPath(const GuestMem& m, const In& in) {
  sim::DemoPath path;
  for (std::uint32_t s = 1; s <= 3; ++s) {
    const std::uint32_t section = kSectionBase + kSectionStride * s;
    for (std::uint32_t e = 0; e < entryCountOf(in, s); ++e) {
      const std::uint32_t at = section + 0x10 + 16 * e, shot = m.read32(at + 0xC);
      const std::uint32_t kind = m.read32(at + 8);
      sim::DemoEntry entry;
      entry.firstNode = static_cast<std::uint16_t>(m.read32(at) & 0xFFFFu);
      entry.lastNode = static_cast<std::uint16_t>(m.read32(at) >> 16);
      entry.shot.moving = (kind & 1) != 0;
      entry.shot.nodeHint = cm::readFloat(m, shot + (entry.shot.moving ? 0x50 : 8));
      entry.shot.easeA = cm::readFloat(m, shot + 0x58);
      entry.shot.easeB = cm::readFloat(m, shot + 0x5C);
      entry.span = cm::readFloat(m, shot + 0x54);
      path.sections[s - 1].push_back(entry);
    }
  }
  return path;
}

sim::CameraConstants readConstants(const GuestMem& m) {
  sim::CameraConstants k;
  k.demoDefaultSpan = cm::readFloat(m, kDefaultSpanWord);
  k.demoTickScale = cm::readFloat(m, kTickScaleWord);
  return k;
}

// The car's words the record reads: its node, its fraction and its lap.
void writeCar(GuestMem& m, const In& in) {
  m.write32(kCar + cm::kCarNode, static_cast<std::uint32_t>(nodeOf(in.f[5], nodeCountOf(in))));
  m.write32(kCar + 0x1D0, f32_to_bits(fractionOf(in.f[6], in.flags >> 20)));
  m.write32(kCar + cm::kCarLap, in.f[7] % 6);
}

// 0x241C70: the table of a section as the search reads it: the first halfwords in `count` entries, the node and the count in the registers.
void prepareSearch(GuestMem& m, const In& in) {
  writeSections(m, in);
  m.write32(kResult, 0xDEADBEEFu);
}
std::uint32_t searchCount(const In& in) { return entryCountOf(in, 1); }
void referenceSearch(GuestMem& m, const In& in) {
  const std::int32_t node = nodeOf(in.f[5], nodeCountOf(in));
  m.write32(kResult, runGenerated(m, sub_00241C70_0x241c70, {static_cast<std::uint32_t>(node), searchCount(in), kSectionBase + kSectionStride + 0x10, 0, 0}, 0.0f, 0.0f));
}
void portSearch(GuestMem& m, const In& in) {
  const sim::DemoPath path = readPath(m, in);
  const std::int32_t node = nodeOf(in.f[5], nodeCountOf(in));
  m.write32(kResult, static_cast<std::uint32_t>(sim::demoEntryAt(path.sections[0], node)));
}

// 0x2418E0: a record in one of its three states, at an entry of the section it picks from or none.
std::uint32_t viewOf(const In& in) { return in.flags >> 28 & 1; }
void prepareRecord(GuestMem& m, const In& in) {
  writeSections(m, in);
  writeCar(m, in);
  const std::uint32_t state = (in.flags >> 24) % 3;
  const std::uint32_t section = viewOf(in) == 0 ? 2 + (in.f[122] & 1) : 1;
  const std::uint32_t entry = in.f[123] % entryCountOf(in, section);
  m.write32(kRecord, state);
  m.write32(kRecord + 4, in.f[124] & 1);
  m.write32(kRecord + 8, in.f[125] % 40);
  m.write32(kRecord + 0xC, in.f[126]);
  m.write32(kRecord + 0x10, state == 0 ? 0 : kSectionBase + kSectionStride * section + 0x10 + 16 * entry);
}
void referenceRecord(GuestMem& m, const In& in) {
  runGenerated(m, sub_002418E0_0x2418e0, {cm::kDemoBlock, kRecord, viewOf(in), kCar, 0}, 0.0f, 0.0f);
}
void portRecord(GuestMem& m, const In& in) {
  const sim::DemoPath path = readPath(m, in);
  sim::DemoRecord record;
  record.state = static_cast<std::int32_t>(m.read32(kRecord));
  record.picked = m.read32(kRecord + 4) != 0;
  record.counter = static_cast<std::int32_t>(m.read32(kRecord + 8));
  record.eased = cm::readFloat(m, kRecord + 0xC);
  if (record.state != 0) {
    const std::uint32_t pointer = m.read32(kRecord + 0x10);
    for (std::uint32_t s = 1; s <= 3; ++s) {
      const std::uint32_t table = kSectionBase + kSectionStride * s + 0x10;
      if (pointer >= table && pointer - table < 16 * kMaxEntries) {
        record.section = static_cast<std::uint8_t>(s);
        record.entry = (pointer - table) / 16;
      }
    }
  }
  const sim::DemoCarWords car{static_cast<std::int32_t>(m.read32(kCar + cm::kCarNode)), cm::readFloat(m, kCar + 0x1D0), static_cast<std::int32_t>(m.read32(kCar + cm::kCarLap))};
  // A state the entry's place makes unreadable (the picked entry beyond the section's count) is not a state the game keeps; the port refuses it and the case leaves the record as it was.
  try {
    sim::stepDemoRecord(record, static_cast<int>(viewOf(in)), car, path, {nodeCountOf(in), reverseOf(in)}, readConstants(m));
  } catch (const sim::SimFault&) {
    return;
  }
  m.write32(kRecord, static_cast<std::uint32_t>(record.state));
  m.write32(kRecord + 4, record.picked ? 1u : 0u);
  m.write32(kRecord + 8, static_cast<std::uint32_t>(record.counter));
  cm::writeFloat(m, kRecord + 0xC, record.eased);
  m.write32(kRecord + 0x10, record.section == 0 ? 0 : kSectionBase + kSectionStride * record.section + 0x10 + 16 * record.entry);
}

int g_failed = 0;
void expect(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++g_failed;
  }
}

// The first input of a seed run on both sides, and every word of the compared regions that differs (the harness reports only that memory differs).
void explain(const Subject& s, std::uint64_t seed, Domain domain) {
  GuestMem ref, port;
  Rng rng(seed);
  const In in = makeInput(rng, domain);
  const std::uint64_t prepSeed = rng.u64();
  prepareNoise(ref, prepSeed);
  prepareNoise(port, prepSeed);
  s.prepare(ref, in);
  s.prepare(port, in);
  g_runtime.violations = {};
  s.reference(ref, in);
  if (g_runtime.violations.count != 0) std::printf("   %s: %u violation(s), the first: %s at %08x\n", s.name, g_runtime.violations.count, g_runtime.violations.first_what, g_runtime.violations.first_address);
  g_runtime.violations = {};
  s.port(port, in);
  for (unsigned i = 0; i < s.regionCount; ++i)
    for (std::uint32_t at = s.regions[i].addr; at < s.regions[i].addr + s.regions[i].bytes; at += 4)
      if (ref.read32(at) != port.read32(at)) std::printf("   %s: %08x original %08x port %08x\n", s.name, at, ref.read32(at), port.read32(at));
}

}  // namespace

int main(int argc, char** argv) {
  std::uint64_t iterations = 20000;
  bool explainFirst = false;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--iterations") == 0 && i + 1 < argc) iterations = std::strtoull(argv[i + 1], nullptr, 10);
    if (std::strcmp(argv[i], "--explain") == 0) explainFirst = true;
  }
  std::printf("%s", kamata::v0::kProvenance);
  v4::registerDemoFunctions(g_runtime);
  g_runtime.setScratchpad(g_scratchpad.data());
  GuestMem memRef, memPort;

  const Subject subjects[] = {
      {"241E10 where the car stands in an entry's range", prepareRange, referenceRange, portRange, {{{kResult, 4}, {}}}, 1},
      {"241C70 the entry a node is in", prepareSearch, referenceSearch, portSearch, {{{kResult, 4}, {}}}, 1},
      {"2418E0 one tick of a record", prepareRecord, referenceRecord, portRecord, {{{kRecord, 0x14}, {}}}, 1},
  };
  for (const Subject& s : subjects) {
    auto c = makeCase(s);
    const Report moderate = run(c, iterations, 1, Domain::Moderate, memRef, memPort);
    print(moderate);
    expect(moderate.ok(), s.name);
    if (!moderate.ok() && explainFirst) explain(s, 1, Domain::Moderate);
    for (Domain d : {Domain::Wide, Domain::Full}) print(run(c, iterations, 2, d, memRef, memPort));  // counted, not required
  }
  std::printf(g_failed ? "%d check(s) failed\n" : "all V0 checks passed\n", g_failed);
  return g_failed ? 1 : 0;
}
