// V0 for the race-start flyover's camera (docs/ledger/intro-ledger.tsv; K3b flyover F3): Fukami's generated functions of the camera's shots, compiled in place under Kamata's own execution layer,
// run beside the ports on fuzzed inputs, memory byte for byte. Three cases: the keyframe point of every kind (0x242750: the five kinds, among them the three the owner's race's camera path never uses:
// the car turned, a place on the course, a place counted from the car), the node the camera stands at (0x241A38: the search outward from a hint) and the camera record of a shot (0x242BA0 for the
// shots without the depth of field's record: the ease, the blend of two keyframes, the course places blended before they are resolved). The pose (0x242450) and the arctangent are not run here:
// Fukami's body of the arctangent is a call into its host maths; `v4_camera_lockstep` compares the pose with the oracle's words over every flyover tick (1,083 of 1,083 exact). Moderate inputs
// must be exact; wide and full ones are counted (the sums overflow, the lane points are 16-bit), as in every V0 of the project.
//
//   intro_v0 [--iterations N] [--explain]
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "ps2_runtime_macros.h"  // Kamata's layer, tests/v0/ee

#include "camera_memory.h"
#include "sim/intro_camera.h"
#include "v0.h"
#include "v0_provenance.h"

void sub_00242750_0x242750(uint8_t*, R5900Context*, PS2Runtime*);
void sub_00241A38_0x241a38(uint8_t*, R5900Context*, PS2Runtime*);
void sub_00242BA0_0x242ba0(uint8_t*, R5900Context*, PS2Runtime*);

namespace kamata::v4 {
void registerIntroFunctions(PS2Runtime& runtime);  // the generated registry (CMake): the addresses a function resumes at
}

namespace {

using namespace kamata;
using namespace kamata::v0;
namespace cm = kamata::v4::camera_memory;

constexpr std::uint32_t kCar = 0x1DB2AB0, kCarBytes = 0xEE0;
constexpr std::uint32_t kStack = 0x1F80000, kReturnAddress = 0x2123F0;
constexpr std::uint32_t kNodes = 0x1E40000, kNodeBytes = 0x40;           // the course's node table
constexpr std::uint32_t kKey = 0x1E50000, kOut = 0x1E50100, kPoint = 0x1E50200, kResult = 0x1E50300;
constexpr std::uint32_t kRecord = 0x1E60000, kShot = 0x1E60100, kCam = 0x1E60400;
constexpr std::uint32_t kNodeTablePointer = cm::kGlobalPointer - 0x591C, kNodeCount = cm::kGlobalPointer - 0x592C;
constexpr unsigned kMaxResumes = 64;
constexpr std::uint32_t kKindTable = 0x31F340;   // the table 0x242750 jumps through by the point kind (rodata)

struct In {
  std::array<std::uint32_t, 96> f{};   // the fuzzed words, as bits; each case says what each is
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

std::uint32_t nodeCountOf(const In& in) { return 1 + (in.flags & 7) % 6; }   // 1 to 6 nodes

// The course's words: the table of nodes (a point and six lane points of four halfwords each), its count and the camera's three constants.
void writeCourse(GuestMem& m, const In& in) {
  const std::uint32_t nodes = nodeCountOf(in);
  m.write32(kNodeTablePointer, kNodes);
  m.write32(kNodeCount, nodes);
  for (std::uint32_t n = 0; n < nodes; ++n) {
    const std::uint32_t at = kNodes + kNodeBytes * n;
    for (std::uint32_t i = 0; i < 4; ++i) m.write32(at + 4 * i, in.f[24 + 4 * n + i]);
    for (std::uint32_t i = 0; i < 12; ++i) m.write32(at + 16 + 4 * i, in.f[48 + 12 * (n % 3) + i] ^ (n * 0x01010101u));   // 24 halfwords of noise bits, whatever the domain
  }
  m.write32(cm::kLaneScaleNegative, in.f[20]);
  m.write32(cm::kLaneScalePositive, in.f[21]);
  m.write32(cm::kNodeSearchScale, in.f[22]);
}

sim::Course readCourse(const GuestMem& m) {
  sim::Course course;
  const std::uint32_t nodes = m.read32(kNodeCount);
  for (std::uint32_t n = 0; n < nodes; ++n) {
    const std::uint32_t at = kNodes + kNodeBytes * n;
    sim::CourseNode node{};
    node.point = cm::readVec4(m, at);
    for (std::uint32_t lane = 0; lane < sim::kLanePoints; ++lane) {
      const std::uint32_t word0 = m.read32(at + 16 + 8 * lane), word1 = m.read32(at + 20 + 8 * lane);
      node.lanePoints[lane].offset = {static_cast<std::int16_t>(word0 & 0xFFFFu), static_cast<std::int16_t>(word0 >> 16), static_cast<std::int16_t>(word1 & 0xFFFFu)};
      node.lanePoints[lane].flags = static_cast<std::int16_t>(word1 >> 16);
    }
    course.nodes.push_back(node);
  }
  return course;
}

sim::CameraConstants readConstants(const GuestMem& m) {
  sim::CameraConstants k;
  k.laneScaleNegative = cm::readFloat(m, cm::kLaneScaleNegative);
  k.laneScalePositive = cm::readFloat(m, cm::kLaneScalePositive);
  k.nodeSearchScale = cm::readFloat(m, cm::kNodeSearchScale);
  return k;
}

// The car's words a keyframe reads: its position, its matrix, its node and its fraction.
void writeCar(GuestMem& m, const In& in) {
  for (std::uint32_t i = 0; i < 4; ++i) m.write32(kCar + 4 * i, in.f[i]);
  for (std::uint32_t i = 0; i < 16; ++i) m.write32(kCar + cm::kCarMatrix + 4 * i, in.f[4 + i]);
  m.write32(kCar + cm::kCarNode, in.flags >> 16 & 0x3FF);
  m.write32(kCar + cm::kCarFraction, in.f[23]);
}

void prepareMemory(GuestMem& m, const In& in, std::uint64_t seed) {
  Rng noise(seed);
  m.fill_noise(kCar, kCarBytes, noise);
  m.fill_noise(kKey, 0x400, noise);
  m.fill_noise(kRecord, 0x500, noise);
  m.fill_noise(kStack - 0x400, 0x400, noise);
  std::memset(g_scratchpad.data(), 0, g_scratchpad.size());
  writeCar(m, in);
  writeCourse(m, in);
  const std::uint32_t labels[5] = {0x242774, 0x242784, 0x2427B4, 0x242794, 0x2427A4};   // the labels of the function's own listing, in the order of the kinds
  for (std::uint32_t k = 0; k < 5; ++k) m.write32(kKindTable + 4 * k, labels[k]);
}

// Runs the generated function: the arguments in a0 to a3 and the parameter in f12, a return address that ends the case, and the resumes a function that calls a part of itself leaves in pc.
std::uint32_t runGenerated(GuestMem& m, void (*function)(uint8_t*, R5900Context*, PS2Runtime*), std::uint32_t a0, std::uint32_t a1, std::uint32_t a2, std::uint32_t a3, float f12) {
  R5900Context ctx;
  ctx.vu0_vf[0] = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f);  // vf0 is the constant (0, 0, 0, 1)
  SET_GPR_U32(&ctx, 4, a0);
  SET_GPR_U32(&ctx, 5, a1);
  SET_GPR_U32(&ctx, 6, a2);
  SET_GPR_U32(&ctx, 7, a3);
  SET_GPR_U32(&ctx, 28, cm::kGlobalPointer);
  SET_GPR_U32(&ctx, 29, kStack);
  SET_GPR_U32(&ctx, 31, kReturnAddress);
  ctx.f[12] = f12;
  function(m.base(), &ctx, &g_runtime);
  for (unsigned resumes = 0; resumes < kMaxResumes && ctx.pc != kReturnAddress; ++resumes) g_runtime.lookupFunction(ctx.pc)(m.base(), &ctx, &g_runtime);
  return GPR_U32(&ctx, 2);
}

struct Subject {
  const char* name;
  void (*generated)(uint8_t*, R5900Context*, PS2Runtime*);
  void (*prepare)(GuestMem&, const In&);          // the case's own words, written on both sides
  void (*reference)(GuestMem&, const In&);        // the generated function's call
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
    prepareMemory(m, in, seed);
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
    std::snprintf(b, sizeof b, "flags=%08x f0..3=%08x %08x %08x %08x key=%08x %08x %08x %08x", in.flags, in.f[0], in.f[1], in.f[2], in.f[3], in.f[8], in.f[9], in.f[10], in.f[11]);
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

void writeVec(GuestMem& m, std::uint32_t at, const core::Vec4& v) { cm::writeVec4(m, at, v); }

// ---- 0x242750: the point of a keyframe ----
sim::IntroPointKind kindOf(const In& in) { return static_cast<sim::IntroPointKind>((in.flags >> 8) % 5); }

void prepareKind(GuestMem& m, const In& in) {
  for (std::uint32_t i = 0; i < 4; ++i) m.write32(kKey + 4 * i, in.f[8 + i]);
  for (std::uint32_t i = 0; i < 4; ++i) m.write32(kOut + 4 * i, 0xDEADBEEFu);
}
void referenceKind(GuestMem& m, const In& in) { runGenerated(m, sub_00242750_0x242750, static_cast<std::uint32_t>(kindOf(in)), kOut, kKey, kCar, 0.0f); }
void portKind(GuestMem& m, const In& in) {
  const sim::IntroCar car = cm::readIntroCar(m, kCar);
  const sim::Course course = readCourse(m);
  writeVec(m, kOut, sim::introPoint(kindOf(in), cm::readVec4(m, kKey), car, course, readConstants(m)));
}

// ---- 0x241A38: the node the camera stands at ----
void prepareNode(GuestMem& m, const In& in) {
  for (std::uint32_t i = 0; i < 4; ++i) m.write32(kPoint + 4 * i, in.f[8 + i]);
  m.write32(kResult, 0xDEADBEEFu);
}
std::int32_t hintOf(const In& in) { return static_cast<std::int32_t>((in.flags >> 12) % nodeCountOf(in)); }
void referenceNode(GuestMem& m, const In& in) { m.write32(kResult, runGenerated(m, sub_00241A38_0x241a38, kPoint, static_cast<std::uint32_t>(hintOf(in)), nodeCountOf(in), 0, 0.0f)); }
void portNode(GuestMem& m, const In& in) {
  m.write32(kResult, static_cast<std::uint32_t>(sim::courseCameraNode(readCourse(m), readConstants(m), cm::readVec4(m, kPoint), hintOf(in))));
}

// ---- 0x242BA0: the camera record of a shot (the kinds without the depth of field's record) ----
// The record: duration, end frame, index, the shot's kind (0 static, 1 moving), the shot's address. The shot: the point kinds (eye and target; moving: eye A, target A, eye B, target B), the keys, the hint and the ease words.
std::uint32_t pointKind(const In& in, unsigned slot) {
  const std::uint32_t k = (in.flags >> (3 * slot)) & 7;
  return in.flags & 0x80000000u ? 3 : k % 5;   // one input in two has the two ends both course places, the path 0x242830 takes before it resolves
}
bool movingOf(const In& in) { return (in.flags >> 24 & 1) != 0 || (in.flags & 0x80000000u) != 0; }
void prepareShot(GuestMem& m, const In& in) {
  m.write32(kRecord + 0, 100u | 100u << 16);
  m.write32(kRecord + 4, 0);
  m.write32(kRecord + 8, movingOf(in) ? 1u : 0u);
  m.write32(kRecord + 0xC, kShot);
  const std::uint32_t keys = movingOf(in) ? 4 : 2;
  for (std::uint32_t k = 0; k < keys; ++k) m.write32(kShot + 4 * k, pointKind(in, k));
  for (std::uint32_t k = 0; k < keys * 4; ++k) m.write32(kShot + 0x10 + 4 * k, in.f[8 + k]);
  if (movingOf(in)) {
    m.write32(kShot + 0x50, in.f[30]);
    m.write32(kShot + 0x58, in.f[31]);
    m.write32(kShot + 0x5C, in.f[32]);
  }
  for (std::uint32_t i = 0; i < 10; ++i) m.write32(kCam + 4 * i, 0xDEADBEEFu);
}
// The parameter: a fuzzed float (mostly outside 0 to 1, where the ease clamps) or, one input in two, a fraction of 0 to 1.
float parameterOf(const In& in) { return in.flags >> 25 & 1 ? static_cast<float>((in.f[33] >> 8) & 0xFFFFu) / 65535.0f : f32_from_bits(in.f[33]); }
void referenceShot(GuestMem& m, const In& in) { runGenerated(m, sub_00242BA0_0x242ba0, kCam, kRecord, kCar, 0xFFFFFFFFu, parameterOf(in)); }
void portShot(GuestMem& m, const In& in) {
  sim::PathShot shot;
  shot.moving = movingOf(in);
  const std::uint32_t keys = shot.moving ? 4 : 2;
  const auto keyAt = [&](std::uint32_t slot) { return cm::readVec4(m, kShot + 0x10 + 0x10 * slot); };
  const auto kindAt = [&](std::uint32_t slot) { return static_cast<sim::IntroPointKind>(m.read32(kShot + 4 * slot)); };
  shot.from = {kindAt(0), kindAt(1), keyAt(0), keyAt(1)};
  if (shot.moving) {
    shot.to = {kindAt(2), kindAt(3), keyAt(2), keyAt(3)};
    shot.easeA = cm::readFloat(m, kShot + 0x58);
    shot.easeB = cm::readFloat(m, kShot + 0x5C);
  }
  (void)keys;
  const sim::IntroView view = sim::introShotView(shot, parameterOf(in), cm::readIntroCar(m, kCar), readCourse(m), readConstants(m));
  core::Vec4 eye = view.eye, target = view.target;
  eye.w = 1.0f;   // the function's last words: 1 in the w lanes of the eye and the target
  target.w = 1.0f;
  writeVec(m, kCam, eye);
  writeVec(m, kCam + 0x10, target);
  cm::writeFloat(m, kCam + 0x20, view.focal);
  cm::writeFloat(m, kCam + 0x24, view.roll);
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
  prepareMemory(ref, in, prepSeed);
  prepareMemory(port, in, prepSeed);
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
  v4::registerIntroFunctions(g_runtime);
  g_runtime.setScratchpad(g_scratchpad.data());
  GuestMem memRef, memPort;

  const Subject subjects[] = {
      {"242750 the point of a keyframe, all five kinds", sub_00242750_0x242750, prepareKind, referenceKind, portKind, {{{kOut, 0x10}, {}}}, 1},
      {"241A38 the node the camera stands at", sub_00241A38_0x241a38, prepareNode, referenceNode, portNode, {{{kResult, 4}, {}}}, 1},
      {"242BA0 the camera record of a shot", sub_00242BA0_0x242ba0, prepareShot, referenceShot, portShot, {{{kCam, 0x28}, {}}}, 1},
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
