// V0 for the draw selection (K3 plan 3A; docs/ledger/select-ledger.tsv): Fukami's generated functions of the selection, compiled in place under Kamata's own execution layer, run
// beside the ports on fuzzed inputs, memory byte for byte. One case for each function the stages replace: the section and octant of the camera's heading (0x21AE80), the pick of a
// visibility list with its two counts by the view's detail word (0x21AF20) and the copy of the list to the draw state (0x21D0B0). A port here is the glue that reads the stage's inputs
// from the guest memory (select_memory.h), runs the stage's own functions and writes the words the original writes. Moderate inputs must be exact; wide and full ones are counted.
//
//   select_v0 [--iterations N]
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "ps2_runtime_macros.h"  // Kamata's layer, tests/v0/ee

#include "assets/executable_image.h"
#include "assets/release.h"
#include "load/fog_data_load.h"
#include "load_test_support.h"
#include "select_memory.h"
#include "sim/draw_select_fog.h"
#include "sim/draw_select_course.h"
#include "sim/draw_select_light.h"
#include "v0.h"
#include "v0_provenance.h"

void sub_0021AE80_0x21ae80(uint8_t*, R5900Context*, PS2Runtime*);
void sub_0021AF20_0x21af20(uint8_t*, R5900Context*, PS2Runtime*);
void sub_0021D0B0_0x21d0b0(uint8_t*, R5900Context*, PS2Runtime*);
void sub_0022AC88_0x22ac88(uint8_t*, R5900Context*, PS2Runtime*);
void sub_0021EAE0_0x21eae0(uint8_t*, R5900Context*, PS2Runtime*);

namespace kamata::v4 {
void registerSelectFunctions(PS2Runtime& runtime);  // the generated registry (CMake): the addresses a selection function can resume at
}

// The registry now names the cull function (0x226EB0), which the selection cases never run, and the draw calls it makes: the V0 of the cull (cull_v0.cpp) records them; here they are a bug of the case.
void sub_00227298_0x227298(uint8_t*, R5900Context* , PS2Runtime* runtime) { runtime->violation("0x227298 reached: the car draw is not run by the selection's V0"); }
void sub_00229290_0x229290(uint8_t*, R5900Context*, PS2Runtime* runtime) { runtime->violation("0x229290 reached: the trail draw is not run by the selection's V0"); }

namespace {

using namespace kamata;
using namespace kamata::v0;
namespace sm = kamata::v4::select_memory;
namespace assets = kamata::assets;
namespace load = kamata::load;

constexpr std::uint32_t kStack = 0x1F80000;
constexpr std::uint32_t kReturnAddress = 0x21D0F0;
constexpr unsigned kMaxResumes = 64;
constexpr std::uint32_t kOutputs = 0x1E50000;            // where the cases' output words go (outside every window the functions read)
constexpr std::uint32_t kListTable = 0x334D78;           // gp - 0x58F8: the pointer to the table of list pointers (the course's model)
constexpr std::uint32_t kTableBase = 0x400000;           // the table: a header of 0xC bytes, then one pointer for each of the lists below
constexpr std::uint32_t kListsAt = 0x401000, kListStride = 0x400, kListCount = 4 * sim::kVisibilityOctants;
constexpr std::uint32_t kMaxListBlocks = 300;
// The light fixture (0x22AC88): a car, the course's light block and the words the function reads.
constexpr std::uint32_t kCar = 0x1DB2AB0, kLightBlock = 0x430000, kLightFlag = 0x334E44, kLightPointer = 0x334E54, kNodeCountWord = 0x334D44, kTintScale = 0x2F57D0;
constexpr std::uint32_t kDirections = 0x1DE0EB0, kColours = 0x1DE0D60, kTintAt = kCar + 0x460;
constexpr std::uint32_t kLightRecords = 6, kLightNodesMax = 90;

struct In {
  std::array<std::uint32_t, 12> f{};
  std::uint32_t flags = 0;
};

PS2Runtime g_runtime;

// An angle: in the moderate domain within a little over a turn either way (the camera's heading is within -2 pi to 2 pi; the octant of a bigger one is the original's odd remainder).
std::uint32_t headingBits(Rng& r, Domain d) {
  if (d != Domain::Moderate) return gen_float_bits(r, d);
  const std::uint32_t sign = r.coin() ? 0x80000000u : 0u;
  return sign | ((127u - 6u + r.below(9u)) << 23) | (r.u32() & 0x007FFFFFu);
}

In makeInput(Rng& r, Domain d) {
  In in;
  for (std::uint32_t i = 0; i < in.f.size(); ++i) in.f[i] = gen_float_bits(r, d);
  in.f[0] = headingBits(r, d);
  in.flags = r.u32() & ~(1u << 29);
  in.flags = d == Domain::Moderate ? in.flags & 0x7FFFFFFFu : in.flags | 0x80000000u;   // the top bit says the light fixture takes the domain's floats, not small ones
  return in;
}

// A float in -4 to 4 by quarters of a thousandth, for the light tables and the car's two lateral words (the moderate domain; the others take arbitrary bits).
float smallFloat(Rng& r) { return (static_cast<float>(r.below(2001)) - 1000.0f) / 250.0f; }

std::uint32_t byteIn(const GuestMem& m, std::uint32_t at) { return (m.read32(at & ~3u) >> (8 * (at & 3u))) & 0xFFu; }

void putByte(GuestMem& m, std::uint32_t at, std::uint32_t value) { m.write32(at & ~3u, (m.read32(at & ~3u) & ~(0xFFu << (8 * (at & 3u)))) | ((value & 0xFFu) << (8 * (at & 3u)))); }

// The course's light block and the car it lights, as the game's memory holds them after the load (the tables' pointers absolute): `count` records in each of two tables, run-length
// tables of pairs (record, length) that cover `nodes` exactly, five station tables of nibbles, the node count word, the flag that enables the light and the tint scale.
void prepareLight(GuestMem& m, const In& in, std::uint64_t seed) {
  Rng r(seed ^ 0xA5A5A5A5DEADBEEFull);
  const bool moderate = in.flags >> 31 == 0;
  const std::uint32_t count = 1 + r.below(kLightRecords), nodes = 8 + r.below(kLightNodesMax - 8);
  const std::uint32_t tables = kLightBlock + 0x30, colours = tables + 0x40 * count, runsA = colours + 0x40 * count, runsB = runsA + 0x100, stationAt = runsB + 0x100;
  m.write32(kLightBlock, count);
  m.write32(kLightBlock + 4, tables);
  m.write32(kLightBlock + 8, colours);
  m.write32(kLightBlock + 12, runsA);
  m.write32(kLightBlock + 16, runsB);
  for (std::uint32_t i = 0; i < 5; ++i) m.write32(kLightBlock + 20 + 4 * i, stationAt + 0x100 * i);
  m.write32(kLightPointer, kLightBlock);
  m.write32(kLightFlag, 0);
  m.write32(kNodeCountWord, nodes);
  for (std::uint32_t i = 0; i < 32 * count; ++i) m.write32(tables + 4 * i, f32_bits(smallFloat(r)));
  for (std::uint32_t table : {runsA, runsB}) {
    std::uint32_t covered = 0, at = table;
    while (covered < nodes) {
      const std::uint32_t length = std::min(1 + r.below(40), nodes - covered);
      putByte(m, at++, r.below(count));
      putByte(m, at++, length);
      covered += length;
    }
  }
  for (std::uint32_t i = 0; i < 5; ++i)
    for (std::uint32_t b = 0; b < (nodes + 1) / 2 + 4; b += 4) m.write32(stationAt + 0x100 * i + b, r.u32());
  for (std::uint32_t i = 0; i < 4; ++i) m.write32(kTintScale + 4 * i, f32_bits(i < 3 ? 128.0f : 1.0f));
  m.write32(kCar + 0x1BC, r.below(nodes));
  m.write32(kCar + 0x1D0, f32_bits(moderate ? smallFloat(r) / 3.0f : f32_from_bits(in.f[2])));
  m.write32(kCar + 0x1D4, f32_bits(moderate ? smallFloat(r) / 2.0f : f32_from_bits(in.f[3])));
}

// The fog fixture (0x21EAE0): the jump table of 0x21EA38 and its stubs, the rows of distances, the keyframe tables of every row, the words the function reads and the chip words it writes
// (which are not compared: the port does not make them). The stubs hold the instructions the original's do, so that the loader's decoder reads them (the original runs the registered code).
constexpr std::uint32_t kFogJumpTable = 0x31E850, kFogStubs = 0x21EA5C, kFogStubBytes = 0x80, kFogRows = 0x2F4170, kFogRowStride = 0x24, kFogRowCount = 15;
constexpr std::uint32_t kFogKeyframePointers = 0x2F4390, kFogKeyframes = 0x440000, kFogTableStride = 0x400, kFogRecordStride = 0x40, kFogCourseWord = 0x334DA4, kFogChipPacket = 0x1E50800;
constexpr std::uint32_t kFogNear = 0x334D7C, kFogFar = 0x334D9C, kFogColour = 0x1DE0880, kFogColourCopy = 0x1DE0890;
constexpr std::int32_t kFogMap[20] = {0, 1, 2, 3, 4, -1, 5, 6, 7, 8, 9, -1, 10, -1, 11, -1, 12, 13, -1, 14};

constexpr std::uint32_t kFogFixtureBit = 1u << 29;   // a subject of the fog sets it: the fixture is only made for it (it needs a node count of its own)

In makeFogInput(Rng& r, Domain d) {
  In in = makeInput(r, d);
  const std::uint32_t modes[5] = {0, 1, 5, 6, 7};   // the detail words -1, 0, 4, 5, 6: the ones that read the one-player view's columns
  in.flags = ((in.flags & ~7u) | modes[(in.flags >> 3) % 5]) | kFogFixtureBit;
  return in;
}

std::uint32_t fogCourseOf(const In& in) { return (in.flags >> 8) % 24; }

std::int32_t fogNodeOf(const In& in, bool moderate) { return moderate ? static_cast<std::int32_t>(in.f[1] % 6000u) - 500 : static_cast<std::int32_t>(in.f[1]); }

void prepareFog(GuestMem& m, const In& in, std::uint64_t seed) {
  Rng r(seed ^ 0x5DEECE66D1234567ull);
  const bool moderate = in.flags >> 31 == 0;
  const Domain domain = moderate ? Domain::Moderate : Domain::Wide;
  for (std::uint32_t key = 0; key < 20; ++key) {
    const std::int32_t row = kFogMap[key];
    const std::uint32_t stub = kFogStubs + 8 * static_cast<std::uint32_t>(row < 0 ? 15 : row);
    m.write32(kFogJumpTable + 4 * key, stub);
    m.write32(stub, 0x03E00008u);
    m.write32(stub + 4, row == 0 ? 0x0000102Du : 0x24020000u | (static_cast<std::uint32_t>(row) & 0xFFFFu));
  }
  for (std::uint32_t row = 0; row < kFogRowCount; ++row) {
    const std::uint32_t at = kFogRows + kFogRowStride * row;
    for (std::uint32_t word = 0; word < 9; ++word) m.write32(at + 4 * word, word == 3 || word == 4 ? (moderate ? r.below(70000) : r.u32()) : r.u32());
    const std::uint32_t table = kFogKeyframes + kFogTableStride * row;
    m.write32(kFogKeyframePointers + 4 * row, table + kFogRecordStride);
    std::int32_t key = 1 + static_cast<std::int32_t>(r.below(5000));
    m.write32(table, static_cast<std::uint32_t>(key + 1 + static_cast<std::int32_t>(r.below(70000))));   // the sentinel before the table: a key above the first
    for (std::uint32_t record = 0; record < 7 && key >= 0; ++record) {
      const std::uint32_t base = table + kFogRecordStride * (record + 1);
      for (std::uint32_t word = 0; word < 16; ++word) m.write32(base + 4 * word, r.u32());
      m.write32(base, static_cast<std::uint32_t>(key));
      for (std::uint32_t lane = 0; lane < 4; ++lane) m.write32(base + 0x10 + 4 * lane, moderate ? f32_bits((static_cast<float>(r.below(3001)) - 200.0f) / 10.0f) : gen_float_bits(r, domain));
      const std::int32_t step = 1 + static_cast<std::int32_t>(r.below(600));
      key = key == 0 ? -1 : (key - step > 0 && record < 5 ? key - step : 0);   // the keys fall and end at 0 within six records; the loop stops after it
    }
  }
  m.write32(kNodeCountWord, 1 + r.below(3000));
  m.write32(0x334DF0, kFogChipPacket);   // gp - 0x5880: where the original stores the colour's packed form
  for (const std::uint32_t at : {0x332EE8u, 0x332EF8u, 0x1DE0CB0u, 0x1DE0E58u, 0x1DE0E5Cu, 0x1DE0E68u}) m.write32(at, f32_bits(100.0f + static_cast<float>(r.below(900))));
}

void runGenerated(GuestMem& m, void (*function)(uint8_t*, R5900Context*, PS2Runtime*), std::uint32_t a0, std::uint32_t a1, std::uint32_t a2, std::uint32_t a3, std::uint32_t t0, std::uint32_t heading);

void callFog(GuestMem& m, const In& in, void (*function)(uint8_t*, R5900Context*, PS2Runtime*)) {
  runGenerated(m, function, fogCourseOf(in), static_cast<std::uint32_t>(fogNodeOf(in, in.flags >> 31 == 0)), 0, 0, 0, 0);
}

// The port: the loader over the fixture's own tables (made into an executable's segments) and the stage; what the original writes of it is the two distances and the colour with its copy.
void portFog(GuestMem& m, const In& in) {
  const auto segment = [&](std::uint32_t at, std::uint32_t bytes) { return kamata::load_test::SegmentSpec{at, std::vector<std::uint8_t>(m.base() + at, m.base() + at + bytes)}; };
  auto image = assets::ExecutableImage::parse(kamata::load_test::makeElf({segment(kFogJumpTable, 20 * 4), segment(kFogStubs, kFogStubBytes), segment(kFogRows, kFogRowStride * kFogRowCount),
                                                                          segment(kFogKeyframePointers, 4 * kFogRowCount), segment(kFogKeyframes, kFogTableStride * kFogRowCount)}));
  if (!image.ok()) throw sim::SimFault("the fog fixture does not make an executable: " + image.error);
  const auto fog = load::loadFogData(image.value, assets::knownReleases()[0].fog, fogCourseOf(in));
  if (!fog.ok()) return;   // a key with no row: the original returns before it writes
  const sim::Fog out = sim::fogAt(fog.value, fogNodeOf(in, in.flags >> 31 == 0), static_cast<std::int32_t>(m.read32(kNodeCountWord)));
  m.write32(kFogNear, static_cast<std::uint32_t>(out.nearWord));
  m.write32(kFogFar, static_cast<std::uint32_t>(out.farWord));
  for (std::uint32_t lane = 0; lane < 4; ++lane) {
    m.write32(kFogColour + 4 * lane, static_cast<std::uint32_t>(out.colour[lane]));
    m.write32(kFogColourCopy + 4 * lane, static_cast<std::uint32_t>(out.colour[lane]));
  }
}

// The game's data words and the list table, with noise around them.
void prepareMemory(GuestMem& m, const In& in, std::uint64_t seed) {
  Rng noise(seed);
  m.fill_noise(0x332D00, 0x80, noise);
  m.fill_noise(0x334D40, 0x100, noise);
  m.fill_noise(kOutputs, 0x400, noise);
  m.fill_noise(0x1DE0880, 0x400, noise);
  m.fill_noise(kStack - 0x400, 0x400, noise);
  sm::writeFloat(m, sm::kFullTurn, 6.2831855f);
  sm::writeFloat(m, sm::kOctantTurn, 0.7853982f);
  // The table of lists: 4 sections of 8 octants, each list a header (a count of at most kMaxListBlocks, four bytes) and its block numbers.
  m.write32(kListTable, kTableBase);
  Rng lists(seed ^ 0x9E3779B97F4A7C15ull);
  for (std::uint32_t i = 0; i < kListCount; ++i) {
    const std::uint32_t list = kListsAt + kListStride * i;
    m.write32(kTableBase + 0xC + 4 * i, list);
    const std::uint32_t count = lists.below(kMaxListBlocks + 1);
    m.write32(list, count);
    // The header's four counts are at most the list's own (the disc's lists all are, `assets::geometry::liftVisibility` checks it): a count past the blocks the list holds is not data.
    std::uint32_t counts = 0;
    for (unsigned byte = 0; byte < 4; ++byte) counts |= (lists.below(count + 1) & 0xFFu) << (8 * byte);
    m.write32(list + 4, counts);
    for (std::uint32_t b = 0; b < kMaxListBlocks; b += 2) m.write32(list + 8 + 2 * b, lists.u32());
  }
  prepareLight(m, in, seed);
  if (in.flags & kFogFixtureBit) prepareFog(m, in, seed);
  // The view's detail word: from before 0 to past 4 (a single-player race has 0).
  m.write32(sm::kDetail, static_cast<std::uint32_t>(static_cast<std::int32_t>(in.flags & 7u) - 1));
}

// Runs the generated function: the arguments in a0 to a3 and t0, the heading in f12, a return address that ends the case.
void runGenerated(GuestMem& m, void (*function)(uint8_t*, R5900Context*, PS2Runtime*), std::uint32_t a0, std::uint32_t a1, std::uint32_t a2, std::uint32_t a3, std::uint32_t t0, std::uint32_t heading) {
  R5900Context ctx;
  ctx.vu0_vf[0] = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f);  // vf0 is the constant (0, 0, 0, 1)
  SET_GPR_U32(&ctx, 4, a0);
  SET_GPR_U32(&ctx, 5, a1);
  SET_GPR_U32(&ctx, 6, a2);
  SET_GPR_U32(&ctx, 7, a3);
  SET_GPR_U32(&ctx, 8, t0);
  ctx.f[12] = f32_from_bits(heading);
  SET_GPR_U32(&ctx, 28, sm::kGlobalPointer);
  SET_GPR_U32(&ctx, 29, kStack);
  SET_GPR_U32(&ctx, 31, kReturnAddress);
  function(m.base(), &ctx, &g_runtime);
  for (unsigned resumes = 0; resumes < kMaxResumes && ctx.pc != kReturnAddress; ++resumes) g_runtime.lookupFunction(ctx.pc)(m.base(), &ctx, &g_runtime);
}

struct Subject {
  const char* name;
  void (*generated)(uint8_t*, R5900Context*, PS2Runtime*);
  void (*call)(GuestMem&, const In&, void (*)(uint8_t*, R5900Context*, PS2Runtime*));
  void (*port)(GuestMem&, const In&);
  std::array<Region, 3> regions;
  unsigned regionCount;
  In (*makeInput)(Rng&, Domain);
};

Case<In, std::uint32_t> makeCase(const Subject& s) {
  Case<In, std::uint32_t> c;
  c.name = s.name;
  for (unsigned i = 0; i < s.regionCount; ++i) c.regions.push_back(s.regions[i]);
  c.make_input = s.makeInput;
  c.prepare = [](GuestMem& m, const In& in, std::uint64_t seed) { prepareMemory(m, in, seed); };
  c.reference = [s](GuestMem& m, const In& in) {
    s.call(m, in, s.generated);
    return 0u;
  };
  c.port = [s](GuestMem& m, const In& in) {
    try {
      s.port(m, in);
    } catch (const sim::SimFault&) {
      // a refusal writes nothing: the comparison then shows the difference
    }
    return 0u;
  };
  c.out_equal = [](const std::uint32_t& a, const std::uint32_t& b) { return a == b; };
  c.describe_in = [](const In& in) {
    char b[160];
    std::snprintf(b, sizeof b, "flags=%08x heading=%08x f1=%08x", in.flags, in.f[0], in.f[1]);
    return std::string(b);
  };
  c.describe_out = [](const std::uint32_t& o) { return std::string(o ? "nonzero" : "zero"); };
  c.take_violations = [] {
    const unsigned v = g_runtime.violations.count;
    g_runtime.violations = {};
    return v;
  };
  return c;
}

sim::DrawConstants constantsOf(const GuestMem& m) { return {sm::readFloat(m, sm::kFullTurn), sm::readFloat(m, sm::kOctantTurn)}; }

// 0x21AE80 (node, &section, &octant) with the heading in f12: the section of the node and the octant of the heading.
std::uint32_t nodeOf(const In& in) { return in.f[1] % 20000u; }

void callSlot(GuestMem& m, const In& in, void (*function)(uint8_t*, R5900Context*, PS2Runtime*)) { runGenerated(m, function, nodeOf(in), kOutputs, kOutputs + 4, 0, 0, in.f[0]); }

void portSlot(GuestMem& m, const In& in) {
  const sim::ListSlot slot = sim::sectionAndOctant(constantsOf(m), static_cast<std::int32_t>(nodeOf(in)), f32_from_bits(in.f[0]));
  m.write32(kOutputs, static_cast<std::uint32_t>(slot.section));
  m.write32(kOutputs + 4, static_cast<std::uint32_t>(slot.octant));
}

// The list the memory holds at table place `index`: its header and block numbers (at most kMaxListBlocks of them).
sim::VisibilityList listAt(const GuestMem& m, std::uint32_t index) {
  const std::uint32_t list = m.read32(kTableBase + 0xC + 4 * index);
  sim::VisibilityList out;
  out.count = m.read32(list);
  const std::uint32_t bytes = m.read32(list + 4);
  out.countView1 = static_cast<std::uint8_t>(bytes);
  out.countView23 = static_cast<std::uint8_t>(bytes >> 8);
  out.nearOther = static_cast<std::uint8_t>(bytes >> 16);
  out.nearView1 = static_cast<std::uint8_t>(bytes >> 24);
  for (std::uint32_t b = 0; b < out.count && b < kMaxListBlocks; ++b) {
    const std::uint32_t word = m.read32(list + 8 + (2 * b & ~3u));
    out.blocks.push_back(static_cast<std::uint16_t>(word >> (16 * (b & 1u))));
  }
  return out;
}

std::uint32_t listIndexOf(const In& in) { return in.flags >> 8 & 0xFFu ? (in.flags >> 8) % kListCount : 0; }

// 0x21AF20 (section, octant, &blocks, &count, &near): the list pointer plus 8, the count and the near count for the view's detail word.
void callPick(GuestMem& m, const In& in, void (*function)(uint8_t*, R5900Context*, PS2Runtime*)) {
  const std::uint32_t index = listIndexOf(in);
  runGenerated(m, function, index / sim::kVisibilityOctants, index % sim::kVisibilityOctants, kOutputs, kOutputs + 4, kOutputs + 8, 0);
}

void portPick(GuestMem& m, const In& in) {
  const std::uint32_t index = listIndexOf(in);
  const sim::VisibleBlocks picked = sim::copyVisibleBlocks(listAt(m, index), static_cast<std::int32_t>(m.read32(sm::kDetail)));
  m.write32(kOutputs, m.read32(kTableBase + 0xC + 4 * index) + 8);
  m.write32(kOutputs + 4, picked.count);
  m.write32(kOutputs + 8, picked.nearCount);
}

// 0x21D0B0 (section, octant): the same pick, copied to the draw state: the two counts and the block numbers, one word each.
void callCopy(GuestMem& m, const In& in, void (*function)(uint8_t*, R5900Context*, PS2Runtime*)) {
  const std::uint32_t index = listIndexOf(in);
  runGenerated(m, function, index / sim::kVisibilityOctants, index % sim::kVisibilityOctants, 0, 0, 0, 0);
}

void portCopy(GuestMem& m, const In& in) {
  const sim::VisibleBlocks picked = sim::copyVisibleBlocks(listAt(m, listIndexOf(in)), static_cast<std::int32_t>(m.read32(sm::kDetail)));
  m.write32(sm::kVisibleCount, picked.count);
  m.write32(sm::kVisibleNear, picked.nearCount);
  for (std::uint32_t i = 0; i < picked.count; ++i) m.write32(sm::kVisibleBlocks + 4 * i, picked.blocks[i]);
}

// The light block in the guest memory, read into the stage's tables (the run-length tables up to the pairs that cover the nodes, the stations to their nibbles).
sim::LightData lightAt(const GuestMem& m, std::uint32_t nodes) {
  sim::LightData light;
  const std::uint32_t count = m.read32(kLightBlock);
  const auto matrices = [&](std::uint32_t at, std::vector<core::Mat4>& out) {
    for (std::uint32_t i = 0; i < count; ++i) {
      core::Mat4 mat;
      for (int row = 0; row < 4; ++row) {
        const std::uint32_t base = at + 64 * i + 16 * static_cast<std::uint32_t>(row);
        mat.row[row] = {sm::readFloat(m, base), sm::readFloat(m, base + 4), sm::readFloat(m, base + 8), sm::readFloat(m, base + 12)};
      }
      out.push_back(mat);
    }
  };
  const auto runs = [&](std::uint32_t at, std::vector<std::uint8_t>& out) {
    std::uint32_t covered = 0;
    while (covered < nodes) {
      out.push_back(static_cast<std::uint8_t>(byteIn(m, at)));
      out.push_back(static_cast<std::uint8_t>(byteIn(m, at + 1)));
      covered += byteIn(m, at + 1);
      at += 2;
    }
  };
  matrices(m.read32(kLightBlock + 4), light.directions);
  matrices(m.read32(kLightBlock + 8), light.colours);
  runs(m.read32(kLightBlock + 12), light.runsA);
  runs(m.read32(kLightBlock + 16), light.runsB);
  for (std::uint32_t i = 0; i < 5; ++i)
    for (std::uint32_t b = 0; b < (nodes + 1) / 2 + 4; ++b) light.stations[i].push_back(static_cast<std::uint8_t>(byteIn(m, m.read32(kLightBlock + 20 + 4 * i) + b)));
  light.nodeCount = nodes;
  light.tintScale = {sm::readFloat(m, kTintScale), sm::readFloat(m, kTintScale + 4), sm::readFloat(m, kTintScale + 8), sm::readFloat(m, kTintScale + 12)};
  return light;
}

// 0x22AC88 (car): the two matrices and the tint.
void callLight(GuestMem& m, const In&, void (*function)(uint8_t*, R5900Context*, PS2Runtime*)) { runGenerated(m, function, kCar, 0, 0, 0, 0, 0); }

void writeMat4(GuestMem& m, std::uint32_t at, const core::Mat4& mat) {
  for (std::uint32_t row = 0; row < 4; ++row) {
    const core::Vec4& v = mat.row[row];
    sm::writeFloat(m, at + 16 * row, v.x);
    sm::writeFloat(m, at + 16 * row + 4, v.y);
    sm::writeFloat(m, at + 16 * row + 8, v.z);
    sm::writeFloat(m, at + 16 * row + 12, v.w);
  }
}

void portLight(GuestMem& m, const In&) {
  const std::uint32_t nodes = m.read32(kNodeCountWord);
  const sim::CarLight light = sim::carLight(lightAt(m, nodes), m.read32(kCar + 0x1BC), sm::readFloat(m, kCar + 0x1D4), sm::readFloat(m, kCar + 0x1D0));
  writeMat4(m, kDirections, light.directions);
  writeMat4(m, kColours, light.colours);
  for (std::uint32_t i = 0; i < 4; ++i) m.write32(kTintAt + 4 * i, static_cast<std::uint32_t>(light.tint[i]));
}

int g_failed = 0;
void expect(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++g_failed;
  }
}

// The failing iteration of a seed run on both sides (the memory persists between iterations as in `run`), and every word of the compared regions that differs (the harness reports
// only that memory differs).
void explain(const Subject& s, std::uint64_t seed, Domain domain, std::uint64_t failing) {
  GuestMem ref, port;
  Rng rng(seed);
  for (std::uint64_t i = 0; i <= failing; ++i) {
    const In in = s.makeInput(rng, domain);
    const std::uint64_t prepSeed = rng.u64();
    prepareMemory(ref, in, prepSeed);
    prepareMemory(port, in, prepSeed);
    s.call(ref, in, s.generated);
    try {
      s.port(port, in);
    } catch (const sim::SimFault& fault) {
      if (i == failing) std::printf("   the port refused: %s\n", fault.what());
    }
    if (i != failing) continue;
    std::printf("   detail word %d, list %u\n", static_cast<std::int32_t>(ref.read32(sm::kDetail)), listIndexOf(in));
    for (unsigned r = 0; r < s.regionCount; ++r)
      for (std::uint32_t at = s.regions[r].addr; at < s.regions[r].addr + s.regions[r].bytes; at += 4)
        if (ref.read32(at) != port.read32(at)) std::printf("   %s: %08x original %08x port %08x\n", s.name, at, ref.read32(at), port.read32(at));
  }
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
  v4::registerSelectFunctions(g_runtime);
  GuestMem memRef, memPort;

  const std::array<Region, 3> slotRegions{{{kOutputs, 8}, {}, {}}};
  const std::array<Region, 3> pickRegions{{{kOutputs, 12}, {}, {}}};
  const std::array<Region, 3> copyRegions{{{sm::kVisibleCount, 8 + 4 * sim::kMaxVisibleBlocks}, {}, {}}};
  const std::array<Region, 3> fogRegions{{{kFogNear, 4}, {kFogFar, 4}, {kFogColour, 0x20}}};
  const std::array<Region, 3> lightRegions{{{kDirections, 0x40}, {kColours, 0x40}, {kTintAt, 0x10}}};

  const Subject subjects[] = {
      {"21AE80 section and octant", sub_0021AE80_0x21ae80, callSlot, portSlot, slotRegions, 1, makeInput},
      {"21AF20 the list and its counts", sub_0021AF20_0x21af20, callPick, portPick, pickRegions, 1, makeInput},
      {"21D0B0 the copy of the list", sub_0021D0B0_0x21d0b0, callCopy, portCopy, copyRegions, 1, makeInput},
      {"22AC88 a car light and tint", sub_0022AC88_0x22ac88, callLight, portLight, lightRegions, 3, makeInput},
      {"21EAE0 the fog", sub_0021EAE0_0x21eae0, callFog, portFog, fogRegions, 3, makeFogInput},
  };
  for (const Subject& s : subjects) {
    auto c = makeCase(s);
    const Report moderate = run(c, iterations, 1, Domain::Moderate, memRef, memPort);
    print(moderate);
    expect(moderate.ok(), s.name);
    if (!moderate.ok() && explainFirst) explain(s, 1, Domain::Moderate, moderate.first_failure_iteration);
    for (Domain d : {Domain::Wide, Domain::Full}) print(run(c, iterations, 2, d, memRef, memPort));  // counted, not required
  }
  std::printf(g_failed ? "%d check(s) failed\n" : "all V0 checks passed\n", g_failed);
  return g_failed ? 1 : 0;
}
