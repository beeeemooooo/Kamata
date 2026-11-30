// V0 for the cars' cull and level of detail (K3 plan 3A; docs/ledger/select-ledger.tsv, group cull): Fukami's generated 0x226EB0, with its callees 0x2CA250, 0x2CACA0 and 0x22C268 compiled
// in place under Kamata's execution layer, beside `sim::carCull`, on fuzzed inputs. The two functions 0x226EB0 ends in (0x229290, the trail bank, and 0x227298, the draw) are recorded, not
// run: what they were given is the case's output, with the words the generated function leaves in the draw record's neighbourhood (none: it writes only its own stack). A port here is
// the glue that reads the function's inputs from the guest memory (the table of models, the draw record, the car, the matrices, the view profile and the LOD row), runs the stage and writes
// the same record of the two calls. Moderate inputs must be exact; wide and full ones are counted. The fixture is a camera and a car chosen so that a case is drawn, culled for the window,
// culled for the distance or behind the eye in a fair share (the counts are printed).
//
//   cull_v0 [--iterations N]
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "ps2_runtime_macros.h"  // Kamata's layer, tests/v0/ee

#include "core/rotation.h"
#include "select_memory.h"
#include "sim/car_cull.h"
#include "sim/view_projection.h"
#include "v0.h"
#include "v0_provenance.h"

void sub_00226EB0_0x226eb0(uint8_t*, R5900Context*, PS2Runtime*);

namespace kamata::v4 {
void registerSelectFunctions(PS2Runtime& runtime);  // the generated registry (CMake)
}

namespace {

using namespace kamata;
using namespace kamata::v0;
namespace sm = kamata::v4::select_memory;

constexpr std::uint32_t kStack = 0x1F80000, kReturnAddress = 0x226EF0;
constexpr unsigned kMaxResumes = 64;
constexpr std::uint32_t kOutputs = 0x1E50000;                      // the two recorded calls
constexpr std::uint32_t kModelTable = 0x1DE6440, kModelObject = 0x450000, kBoxAt = 0x451000;
constexpr std::uint32_t kRecord = 0x1DE11B0, kCar = 0x1DB2AB0;
constexpr std::uint32_t kWorldToScreen = 0x1DE0D20, kWorldToView = 0x1DE0CE0, kFocal = 0x1DE0CB0, kProfile = 0x333B80, kRows = 0x2F5460;

struct In {
  std::array<std::uint32_t, 16> f{};
  std::uint32_t flags = 0;
};

PS2Runtime g_runtime;
unsigned g_drawn = 0, g_hidden = 0, g_far = 0;

// The two recorded calls: the trail bank's (a0 the record, f12 the depth) and the draw's (a0 the car, a1 the record, a2 the level, a3 the flag). Words: [0] trail calls, [1] its f12 bits,
// [2] its record, [3] draw calls, [4] its car, [5] its record, [6] its level, [7] its flag.
void recordTrail(uint8_t* rdram, R5900Context* ctx, PS2Runtime*) {
  std::uint32_t bits;
  const float f = ctx->f[12];
  std::memcpy(&bits, &f, 4);
  std::uint32_t count;
  std::memcpy(&count, rdram + kOutputs, 4);
  ++count;
  std::memcpy(rdram + kOutputs, &count, 4);
  std::memcpy(rdram + kOutputs + 4, &bits, 4);
  const std::uint32_t record = GPR_U32(ctx, 4);
  std::memcpy(rdram + kOutputs + 8, &record, 4);
  ctx->pc = GPR_U32(ctx, 31);
}

void recordDraw(uint8_t* rdram, R5900Context* ctx, PS2Runtime*) {
  std::uint32_t count;
  std::memcpy(&count, rdram + kOutputs + 12, 4);
  ++count;
  std::memcpy(rdram + kOutputs + 12, &count, 4);
  const std::uint32_t words[4] = {GPR_U32(ctx, 4), GPR_U32(ctx, 5), GPR_U32(ctx, 6), GPR_U32(ctx, 7)};
  std::memcpy(rdram + kOutputs + 16, words, sizeof words);
  ctx->pc = GPR_U32(ctx, 31);
}

}  // namespace

extern "C++" {
// The generated function names its callees in a branch it takes only when the registry lacks one; both are registered, so these only satisfy the linker.
void sub_00227298_0x227298(uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) { recordDraw(rdram, ctx, runtime); }
void sub_00229290_0x229290(uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) { recordTrail(rdram, ctx, runtime); }
}

namespace {

float smallFloat(Rng& r, float limit) { return (static_cast<float>(r.below(20001)) - 10000.0f) / 10000.0f * limit; }

In makeInput(Rng& r, Domain d) {
  In in;
  for (std::uint32_t i = 0; i < in.f.size(); ++i) in.f[i] = gen_float_bits(r, d);
  in.flags = r.u32();
  in.flags = d == Domain::Moderate ? in.flags & 0x7FFFFFFFu : in.flags | 0x80000000u;   // the top bit says the fixture takes the domain's floats, not a made scene
  return in;
}

// A camera, a car and a box chosen to land in the window about half the time, or the domain's own floats.
void prepareMemory(GuestMem& m, const In& in, std::uint64_t seed) {
  Rng noise(seed);
  m.fill_noise(kOutputs, 0x40, noise);
  m.fill_noise(kModelTable, 0x40, noise);
  m.fill_noise(kRecord, 0x80, noise);
  m.fill_noise(kWorldToScreen, 0x60, noise);
  m.fill_noise(kStack - 0x400, 0x400, noise);
  Rng r(seed ^ 0xC0FFEE1234ABCDEFull);
  const bool moderate = in.flags >> 31 == 0;
  std::memset(m.base() + kOutputs, 0, 0x20);
  // The model: the record names model `index`, whose object points at the box (x, x, y, y, z, z).
  const std::uint32_t index = r.below(18);
  m.write32(kRecord, index);
  m.write32(kModelTable + 16 * index, kModelObject);
  m.write32(kModelObject + 4, kBoxAt);
  const float halfX = 0.5f + 1.5f * static_cast<float>(r.below(100)) / 100.0f, halfZ = 1.0f + 3.0f * static_cast<float>(r.below(100)) / 100.0f, top = 0.5f + static_cast<float>(r.below(100)) / 100.0f;
  const float box[6] = {-halfX, halfX, -top, 0.1f, -halfZ, halfZ};
  for (std::uint32_t i = 0; i < 6; ++i) m.write32(kBoxAt + 4 * i, moderate ? f32_bits(box[i]) : in.f[i]);
  // The camera: a projection like the race's with a random focal length and near plane, the camera turned by a random yaw and moved.
  sim::Projection p;
  p.focal = 400.0f + static_cast<float>(r.below(2000));
  p.xScale = 1.0f;
  p.yScale = 0.46f;
  p.centreX = p.centreY = 2048.0f;
  p.depthMin = 1.0f;
  p.depthMax = 16777215.0f;
  p.nearDistance = 1.0f + static_cast<float>(r.below(60));
  p.farDistance = 65535.0f;
  const core::Mat4 view = core::translated(core::rotateRows(core::rotationY(smallFloat(r, 0.4f)), core::identity()), {smallFloat(r, 200.0f), smallFloat(r, 20.0f), smallFloat(r, 200.0f), 0.0f});
  const core::Mat4 screen = sim::worldToScreen(view, sim::viewToScreen(p));
  const auto put = [&](std::uint32_t at, const core::Mat4& mat) {
    for (std::uint32_t row = 0; row < 4; ++row) {
      const core::Vec4& v = mat.row[row];
      m.writef(at + 16 * row, v.x);
      m.writef(at + 16 * row + 4, v.y);
      m.writef(at + 16 * row + 8, v.z);
      m.writef(at + 16 * row + 12, v.w);
    }
  };
  put(kWorldToScreen, screen);
  put(kWorldToView, view);
  m.writef(kFocal, p.focal);
  // The car: a body matrix turned about y with its translation in front of the camera (and sometimes beside, behind or far), the car's position vector at the matrix's.
  const float depth = static_cast<float>(r.below(200000)) / 10.0f - 2000.0f;   // in 1/16 units: some behind the eye, some beyond the cull distance
  const float side = smallFloat(r, 1.0f) * (depth > 0.0f ? depth : 1000.0f) * 0.9f;
  core::Mat4 body = core::rotateRows(core::rotationY(smallFloat(r, 3.1f)), core::identity());
  body.row[3] = {side, smallFloat(r, 40.0f), depth, 1.0f};
  put(kRecord + 0x10, body);
  m.writef(kCar, body.row[3].x);
  m.writef(kCar + 4, body.row[3].y);
  m.writef(kCar + 8, body.row[3].z);
  m.writef(kCar + 12, 16.0f);
  if (!moderate) {
    for (std::uint32_t i = 0; i < 16; ++i) m.write32(kWorldToScreen + 4 * i, in.f[i]);
    for (std::uint32_t i = 0; i < 4; ++i) m.write32(kCar + 4 * i, in.f[(i + 6) % 16]);
    m.write32(kFocal, in.f[10]);
  }
  // The view profile and the LOD row it picks: the stock row of the driver's view, or the chase view's (profile 2).
  const std::uint32_t profile = r.below(3);
  m.write32(kProfile, profile);
  const float rows[3][5] = {{0.0f, 0.52f, 0.75f, 1.8f, 8.0f}, {0.0f, 0.52f, 0.75f, 1.8f, 8.0f}, {0.3f, 0.7f, 0.0f, 3.0f, 6.0f}};
  for (std::uint32_t row = 0; row < 3; ++row)
    for (std::uint32_t word = 0; word < 5; ++word) m.writef(kRows + 0x14 * row + 4 * word, rows[row][word]);
}

void runGenerated(GuestMem& m) {
  R5900Context ctx;
  ctx.vu0_vf[0] = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f);  // vf0 is the constant (0, 0, 0, 1)
  SET_GPR_U32(&ctx, 4, kCar);
  SET_GPR_U32(&ctx, 5, kRecord);
  SET_GPR_U32(&ctx, 28, sm::kGlobalPointer);
  SET_GPR_U32(&ctx, 29, kStack);
  SET_GPR_U32(&ctx, 31, kReturnAddress);
  sub_00226EB0_0x226eb0(m.base(), &ctx, &g_runtime);
  for (unsigned resumes = 0; resumes < kMaxResumes && ctx.pc != kReturnAddress; ++resumes) g_runtime.lookupFunction(ctx.pc)(m.base(), &ctx, &g_runtime);
}

core::Mat4 matrixAt(const GuestMem& m, std::uint32_t at) {
  core::Mat4 mat;
  for (std::uint32_t row = 0; row < 4; ++row) mat.row[row] = {m.readf(at + 16 * row), m.readf(at + 16 * row + 4), m.readf(at + 16 * row + 8), m.readf(at + 16 * row + 12)};
  return mat;
}

void portCull(GuestMem& m) {
  const std::uint32_t box = m.read32(m.read32(kModelTable + 16 * m.read32(kRecord)) + 4);
  const sim::CarBounds bounds{{m.readf(box), m.readf(box + 4)}, {m.readf(box + 8), m.readf(box + 12)}, {m.readf(box + 16), m.readf(box + 20)}};
  const std::uint32_t profile = m.read32(kProfile);
  sim::LodRow row;
  const std::uint32_t at = kRows + 0x14 * profile;
  for (std::uint32_t i = 0; i < 4; ++i) row.level[i] = m.readf(at + 4 * i);
  row.cullDistance = m.readf(at + 0x10);
  const core::Vec4 position{m.readf(kCar), m.readf(kCar + 4), m.readf(kCar + 8), m.readf(kCar + 12)};
  const sim::CarCull cull = sim::carCull(position, matrixAt(m, kRecord + 0x10), bounds, matrixAt(m, kWorldToScreen), matrixAt(m, kWorldToView), m.readf(kFocal), row);
  // The trail bank is given the record and the depth (1.0 for a car that is not drawn); the draw, for a drawn car, the car, the record, the level and 1.
  m.write32(kOutputs, 1);
  m.writef(kOutputs + 4, cull.depth);
  m.write32(kOutputs + 8, kRecord);
  if (cull.drawn) {
    m.write32(kOutputs + 12, 1);
    m.write32(kOutputs + 16, kCar);
    m.write32(kOutputs + 20, kRecord);
    m.write32(kOutputs + 24, static_cast<std::uint32_t>(cull.level));
    m.write32(kOutputs + 28, 1);
  }
  (cull.drawn ? g_drawn : (cull.tooFar ? g_far : g_hidden)) += 1;
}

Case<In, std::uint32_t> makeCase() {
  Case<In, std::uint32_t> c;
  c.name = "226EB0 the cull and level of a car";
  c.regions.push_back({kOutputs, 0x20});
  c.make_input = makeInput;
  c.prepare = [](GuestMem& m, const In& in, std::uint64_t seed) { prepareMemory(m, in, seed); };
  c.reference = [](GuestMem& m, const In&) {
    runGenerated(m);
    return 0u;
  };
  c.port = [](GuestMem& m, const In&) {
    portCull(m);
    return 0u;
  };
  c.out_equal = [](const std::uint32_t& a, const std::uint32_t& b) { return a == b; };
  c.describe_in = [](const In& in) {
    char b[120];
    std::snprintf(b, sizeof b, "flags=%08x f0=%08x", in.flags, in.f[0]);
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

}  // namespace

int main(int argc, char** argv) {
  std::uint64_t iterations = 20000;
  for (int i = 1; i < argc; ++i)
    if (std::strcmp(argv[i], "--iterations") == 0 && i + 1 < argc) iterations = std::strtoull(argv[i + 1], nullptr, 10);
  std::printf("%s", kamata::v0::kProvenance);
  v4::registerSelectFunctions(g_runtime);
  g_runtime.registerFunction(0x227298u, &sub_00227298_0x227298);
  g_runtime.registerFunction(0x229290u, &sub_00229290_0x229290);
  GuestMem memRef, memPort;
  auto c = makeCase();
  const Report moderate = run(c, iterations, 1, Domain::Moderate, memRef, memPort);
  print(moderate);
  std::printf("   the moderate cases: %u drawn, %u hidden (behind the eye or off the window), %u beyond the cull distance\n", g_drawn, g_hidden, g_far);
  int failed = moderate.ok() ? 0 : 1;
  if (failed) std::printf("FAIL: %s\n", c.name.c_str());
  for (Domain d : {Domain::Wide, Domain::Full}) print(run(c, iterations, 2, d, memRef, memPort));   // counted, not required
  std::printf(failed ? "%d check(s) failed\n" : "all V0 checks passed\n", failed);
  return failed ? 1 : 0;
}
