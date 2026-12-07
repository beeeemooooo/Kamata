// V0 for the race camera (K3 plan 3A; docs/ledger/camera-ledger.tsv): Fukami's generated functions of the camera, compiled in place under Kamata's own execution layer,
// run beside the ports on fuzzed inputs, memory byte for byte. One case for each function the stage replaces: the view and look-back buttons (0x200E28), the race
// camera's driver of the view (0x200518, mode 0 with either look-back state: 0x2001B8 and 0x200338; modes 1 to 3: the chase camera with its ground test 0x20B4F8, the camera above the car, the mirror view), the matrix 0x220E10 builds from the pose (its world-to-view
// part, 0x220C88), the sound's listener (0x2169E0) and the replay's free views: view 2 (0x200F60 with its filter 0x201028; the pad's scheme and buttons fuzzed), and view 3 (0x21EFA8) with its two
// place functions (0x242038 the place in a course node's quad, 0x21ED90 the road edge's point), the last three over a made-up ring course, moderate inputs only. A port here is the glue that reads the stage's inputs from the guest memory (camera_memory.h), runs the stage's
// own functions and writes the words the original writes. Moderate inputs must be exact; wide and full ones are counted (the rotation and the sums can overflow or
// flush there), as in every V0 of the project.
//
//   camera_v0 [--iterations N] [--only <text>] [--explain]
//
// `--explain` prints, for a case that failed, the first input's differing words; the environment variable CAMV0_ALWAYS_EXPLAIN makes it explain the passing cases too.
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "ps2_runtime_macros.h"  // Kamata's layer, tests/v0/ee

#include "camera_memory.h"
#include "core/atan.h"
#include "sim/camera_stage.h"
#include "sim/course_place.h"
#include "v0.h"
#include "v0_provenance.h"

void sub_002001B8_0x2001b8(uint8_t*, R5900Context*, PS2Runtime*);
void sub_00200E28_0x200e28(uint8_t*, R5900Context*, PS2Runtime*);
void sub_00200518_0x200518(uint8_t*, R5900Context*, PS2Runtime*);
void sub_00220E10_0x220e10(uint8_t*, R5900Context*, PS2Runtime*);
void sub_002169E0_0x2169e0(uint8_t*, R5900Context*, PS2Runtime*);
void sub_00200F60_0x200f60(uint8_t*, R5900Context*, PS2Runtime*);
void sub_0021EFA8_0x21efa8(uint8_t*, R5900Context*, PS2Runtime*);
void sub_00242038_0x242038(uint8_t*, R5900Context*, PS2Runtime*);
void sub_0021ED90_0x21ed90(uint8_t*, R5900Context*, PS2Runtime*);

namespace kamata::v4 {
void registerCameraFunctions(PS2Runtime& runtime);  // the generated registry (CMake): the addresses a camera function can resume at
}

namespace {

using namespace kamata;
using namespace kamata::v0;
namespace cm = kamata::v4::camera_memory;

constexpr std::uint32_t kCar = 0x1DB2AB0;       // car 0 of the pool
constexpr std::uint32_t kCarBytes = 0xEE0;
constexpr std::uint32_t kStack = 0x1F80000;
constexpr std::uint32_t kReturnAddress = 0x2123F0;
constexpr std::uint32_t kJumpTable = 0x31E500;  // the table 0x200518 reads its mode's label from (rodata)
constexpr unsigned kMaxResumes = 64;

struct In {
  std::array<std::uint32_t, 40> f{};  // the fuzzed floats, as bits; each case says what each is
  std::uint32_t flags = 0;
  std::array<std::uint32_t, 64> g{};  // more floats, for the free view 2's case (its 29 data words, the filter and the car's matrix)
  std::array<std::uint32_t, 8> h{};   // and integers: the frame word and its distance to the last, the car slot, the control scheme, the buttons, the pad's bytes
};

PS2Runtime g_runtime;
std::array<std::uint8_t, 0x4000> g_scratchpad{};

void writeByte(GuestMem& m, std::uint32_t address, std::uint32_t value) {
  const std::uint32_t word = address & ~3u, shift = 8 * (address & 3u);
  m.write32(word, (m.read32(word) & ~(0xFFu << shift)) | ((value & 0xFFu) << shift));
}

void writeHalf(GuestMem& m, std::uint32_t address, std::uint32_t value) {
  const std::uint32_t word = address & ~3u, shift = 8 * (address & 3u);
  m.write32(word, (m.read32(word) & ~(0xFFFFu << shift)) | ((value & 0xFFFFu) << shift));
}

// An angle: in the moderate domain within a few radians (the game's angles; the polynomial of its sine is exact for any angle, and a huge one overflows it).
std::uint32_t angleBits(Rng& r, Domain d) {
  if (d != Domain::Moderate) return gen_float_bits(r, d);
  const std::uint32_t sign = r.coin() ? 0x80000000u : 0u;
  return sign | ((127u - 12u + r.below(15u)) << 23) | (r.u32() & 0x007FFFFFu);
}

std::uint32_t positiveBits(Rng& r, Domain d) { return gen_float_bits(r, d) & 0x7FFFFFFFu; }

In makeInput(Rng& r, Domain d) {
  In in;
  for (std::uint32_t i = 0; i < in.f.size(); ++i) in.f[i] = gen_float_bits(r, d);
  for (std::uint32_t i = 8; i < 12; ++i) in.f[i] = angleBits(r, d);        // the car's angles; the camera's own angles (20..23) too
  for (std::uint32_t i = 20; i < 24; ++i) in.f[i] = angleBits(r, d);
  in.f[26] = angleBits(r, d);                                              // the look-back turn
  in.f[34] = positiveBits(r, d);                                           // the position scale, positive like the game's 16
  in.flags = r.u32();
  for (std::uint32_t i = 0; i < in.g.size(); ++i) in.g[i] = gen_float_bits(r, d);
  for (std::uint32_t i = 0; i < in.h.size(); ++i) in.h[i] = r.u32();
  for (std::uint32_t i = 0; i < 32; ++i) in.g[i] = angleBits(r, d);   // the free view's words, the time step and the filter's: angles of a few radians at most (a huge one sends the sine into its long reduction, whose tables are not here)
  in.g[29] = in.g[29] & 0x7FFFFFFFu;
  return in;
}

// Fills the memory the cases share: noise everywhere a function may look, then the words that must have a meaning, from `in`.
void prepareMemory(GuestMem& m, const In& in, std::uint64_t seed, bool lookBackHeld, bool intro) {
  Rng noise(seed);
  m.fill_noise(0x1DE0C00, 0x300, noise);
  m.fill_noise(0x1DC0B00, 0x40, noise);
  m.fill_noise(0x332600, 0x200, noise);
  m.fill_noise(0x334D40, 0x40, noise);
  m.fill_noise(0x1DBFCE0, 0x100, noise);
  m.fill_noise(0x1DC0130, 0x60, noise);
  m.fill_noise(kCar, kCarBytes, noise);
  m.fill_noise(cm::kListener, 0x70, noise);
  m.fill_noise(0x1DE0EF0, 0x2C0, noise);
  m.fill_noise(kStack - 0x400, 0x400, noise);
  for (std::uint32_t at = 0x1DE0EF0; at < 0x1DE11C0; at += 4) m.write32(at, 0);  // the lamp table's flags (0x229020) end at its first byte below zero: none
  // The data words.
  cm::writeFloat(m, cm::kFocalConstant, f32_from_bits(in.f[24]));
  cm::writeFloat(m, cm::kDriverDropConstant, f32_from_bits(in.f[25]));
  cm::writeFloat(m, cm::kLookBackWrapHigh, f32_from_bits(in.f[26]));
  cm::writeFloat(m, cm::kLookBackDropConstant, f32_from_bits(in.f[27]));
  cm::writeFloat(m, cm::kLookBackWrapHighBy, f32_from_bits(in.f[28]));
  cm::writeFloat(m, cm::kLookBackWrapLow, f32_from_bits(in.f[29]));
  cm::writeFloat(m, cm::kLookBackWrapLowBy, f32_from_bits(in.f[30]));
  cm::writeFloat(m, cm::kFarConstant, f32_from_bits(in.f[31]));
  for (std::uint32_t offset : {0x6BB4u, 0x6BB0u, 0x6BACu}) m.write32(cm::kGlobalPointer - offset, 0x3FC90FDBu);  // pi/2, one a rotation (core/rotation.h)
  const std::uint32_t coefficients[4] = {0x362E9C14u, 0xB94FB21Fu, 0x3C08873Eu, 0xBE2AAAA4u};  // the polynomial of the sine, the game's table at 0x316D40
  for (std::uint32_t i = 0; i < 4; ++i) m.write32(0x316D40u + 4 * i, coefficients[i]);
  m.write32(0x334D48, 0x1DE0000);  // the pointer 0x200518 adds 0x880 to (the driver's view uses it)
  cm::writeFloat(m, cm::kPositionScale, f32_from_bits(in.f[34]));
  // The car and its footprint, the hub's list and the words about the race.
  for (std::uint32_t i = 0; i < 4; ++i) {
    m.write32(kCar + 4 * i, in.f[i]);               // +0x0, the body's position
    m.write32(kCar + cm::kCarPosition + 4 * i, in.f[4 + i]);
    m.write32(kCar + cm::kCarAngles + 4 * i, in.f[8 + i]);
    m.write32(kCar + cm::kCarVelocity + 4 * i, in.f[12 + i]);
  }
  m.write32(kCar + cm::kCarFootprintFront, in.f[16]);
  m.write32(kCar + cm::kCarFootprintRear, in.f[17]);
  m.write32(kCar + cm::kCarNode, in.f[18]);
  m.write32(cm::kAllCars, kCar);
  m.write32(cm::kRaceMode, in.flags & 1 ? 8 : 0);          // never 6: the two-player race is refused by the stage
  m.write32(cm::kPlayerCount, (in.flags >> 1) & 3 ? 1 : 0);
  m.write32(cm::kGameMode, intro && ((in.flags >> 3) & 1) ? 0 : 1 + ((in.flags >> 4) & 1));
  m.write32(cm::kSilence, 0);
  // The camera's own words: the mode word 0 or 1, the look-back word the game's 0.0 or 1.0, the pose and the block as left by the last tick.
  m.write32(cm::kMode, (in.flags >> 5) & 1);
  m.write32(cm::kViewChanged, 0);                      // the game leaves it 0 at the end of a tick
  cm::writeFloat(m, cm::kLookingBack, lookBackHeld ? 1.0f : 0.0f);
  for (std::uint32_t i = 0; i < 4; ++i) {
    m.write32(cm::kAngles + 4 * i, in.f[20 + i]);
    m.write32(cm::kEye + 4 * i, in.f[36 + i]);
  }
  // The pad's two bytes of player 0, and the label table 0x200518 jumps through (labels of the function's own listing, which a case of mode 0 reaches).
  writeByte(m, cm::kPadExtras, (in.flags >> 6) & 1);
  writeByte(m, cm::kPadExtras + 1, (in.flags >> 7) & 1);
  m.write32(kJumpTable + 0, 0x2005CC);
  m.write32(kJumpTable + 4, 0x200600);
  m.write32(kJumpTable + 8, 0x2009C4);
  m.write32(kJumpTable + 12, 0x200B18);
  m.write32(kJumpTable + 16, 0x200C8C);
}

// What the free view 2 (0x200F60) reads beyond the camera's: its data words, the clock, the filter, the pad of player 0, the car's matrix and the arctangent table 0x207438 takes its angles from.
constexpr std::uint32_t kAtanTableAddress = 0x2E2820;

// Player 0's pad words the free views read (0x20FC80, 0x20FDE8's callers) and the jump table of 0x20FC80, from `h`: the scheme (h[3] modulo 6), the held buttons (h[4]), the analog bytes and the wheel
// (h[5], h[6]), scheme 4's axis (h[7]) and the steering setup's three bytes.
void preparePad(GuestMem& m, const std::array<std::uint32_t, 8>& h) {
  m.write32(cm::kPadScheme, h[3] % 6);
  writeHalf(m, cm::kPadHeld, h[4]);
  for (std::uint32_t i = 0; i < 16; ++i) writeByte(m, cm::kPadAnalog + i, h[5 + i / 8] >> (4 * (i % 8)));
  writeHalf(m, cm::kPadWheel, h[6] >> 3);
  writeHalf(m, cm::kPadAxis, h[7] % 401u - 200u);   // scheme 4's reading: a couple of hundred at most (the game's is within 127), so that the angle stays within a few radians
  writeByte(m, cm::kPadSetup, h[5] >> 9);
  writeByte(m, cm::kPadSetup + 2, h[6] >> 11);
  writeByte(m, cm::kPadSetup + 5, h[7] >> 13);
  static const std::uint32_t padJumpTable[35] = {0x20fcd0, 0x20fcdc, 0x20fce8, 0x20fcf4, 0x20fd00, 0x20fd0c, 0x20fd18, 0x20fd20, 0x20fd28, 0x20fd30, 0x20fd38, 0x20fd40,
                                                 0x20fd48, 0x20fd50, 0x20fd58, 0x20fd60, 0x20fd68, 0x20fd70, 0x20fd58, 0x20fd60, 0x20fd68, 0x20fd70, 0x20fd78, 0x20fd80,
                                                 0x20fd88, 0x20fd90, 0x20fd98, 0x20fda0, 0x20fda8, 0x20fdb0, 0x20fdb8, 0x20fdc0, 0x20fdc8, 0x20fdd0, 0x20fdd8};   // 0x31E570: 0x20FC80's labels (read from the executable)
  for (std::uint32_t i = 0; i < 35; ++i) m.write32(0x31E570u + 4 * i, padJumpTable[i]);
}

// The arctangent table of 0x207438 and the words around it (the angle wraps of 0x211C68, the table's own constants through gp): what the free views and the chase camera's ground test (0x20B4F8) look an angle up in.
const std::vector<float>& atanTable() {
  static const std::vector<float> table = [] {
    std::vector<float> t(16384);
    for (std::uint32_t i = 0; i < t.size(); ++i) t[i] = static_cast<float>(std::atan(static_cast<double>(i) / 16383.0));
    return t;
  }();
  return table;
}

void prepareMathTables(GuestMem& m) {
  const std::uint32_t angleWords[4] = {0x40490FDBu, 0x40C90FDBu, 0xC0490FDBu, 0x40C90FDBu};   // 0x211C68's pi, two pi, -pi and two pi (gp - 0x7A58)
  for (std::uint32_t i = 0; i < 4; ++i) m.write32(cm::kGlobalPointer - 0x7A58 + 4 * i, angleWords[i]);
  const std::uint32_t atanConstants[8] = {0x3FC90FDBu, 0xBFC90FDBu, 0x40490FDBu, 0x467FFC00u, 0x40490FDBu, 0x467FFC00u, 0x3FC90FDBu, 0x3FC90FDBu};   // beside the table, read through gp
  for (std::uint32_t i = 0; i < 8; ++i) m.write32(cm::kGlobalPointer - 0x7A84 + 4 * i, atanConstants[i]);
  const std::vector<float>& table = atanTable();
  for (std::uint32_t i = 0; i < 16384; ++i) cm::writeFloat(m, kAtanTableAddress + 4 * i, table[i]);
}

void prepareFreeView(GuestMem& m, const In& in) {
  for (std::uint32_t i = 0; i < 29; ++i) m.write32(cm::kFreeCarWords + 4 * i, in.g[i]);
  m.write32(cm::kTimeStep, in.g[29]);
  cm::writeFloat(m, cm::kFreeCarWords + 4 * 23, 0.5f + static_cast<float>(in.h[1] >> 24) / 32.0f);   // scheme 4's divisor (the game's is a few units): a near-zero one makes an angle of millions, whose sine takes the long reduction (its tables are not here)
  for (std::uint32_t i = 0; i < 16; ++i) m.write32(kCar + cm::kCarMatrix + 4 * i, in.g[32 + i]);
  const std::uint32_t frame = in.h[0];
  const std::uint32_t distances[6] = {1u, 1u, 0u, 2u, 0xFFFFFFFFu, in.h[1]};
  m.write32(cm::kFrameWord, frame);
  m.write32(cm::kFreeCarCounter, frame - distances[in.h[1] % 6]);
  m.write32(cm::kFreeCarSlot, (in.h[2] & 3) != 0 ? 0u : 1u + in.h[2] % 3);
  m.write32(cm::kFreeCarCap, in.g[30]);
  m.write32(cm::kFreeCarAngle, in.g[31]);
  m.write32(cm::kFreeCarSpare, in.g[48]);
  m.write32(cm::kFreeCarSpare + 4, in.g[49]);
  preparePad(m, in.h);
  prepareMathTables(m);
}

// Runs the generated function: the arguments in a0 to a2, a return address that ends the case, and the resumes a function that calls a part of itself leaves in pc.
void runGenerated(GuestMem& m, void (*function)(uint8_t*, R5900Context*, PS2Runtime*), std::uint32_t a0, std::uint32_t a1, std::uint32_t a2) {
  R5900Context ctx;
  ctx.vu0_vf[0] = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f);  // vf0 is the constant (0, 0, 0, 1)
  SET_GPR_U32(&ctx, 4, a0);
  SET_GPR_U32(&ctx, 5, a1);
  SET_GPR_U32(&ctx, 6, a2);
  SET_GPR_U32(&ctx, 28, cm::kGlobalPointer);
  SET_GPR_U32(&ctx, 29, kStack);
  SET_GPR_U32(&ctx, 31, kReturnAddress);
  function(m.base(), &ctx, &g_runtime);
  for (unsigned resumes = 0; resumes < kMaxResumes && ctx.pc != kReturnAddress; ++resumes) g_runtime.lookupFunction(ctx.pc)(m.base(), &ctx, &g_runtime);
}

struct Subject {
  const char* name;
  void (*generated)(uint8_t*, R5900Context*, PS2Runtime*);
  std::uint32_t a0, a1, a2;
  bool lookBackHeld;                                          // the look-back word the case starts from (0x200518 takes the pose of either)
  bool intro;                                                 // the game's mode word may be 0 (the buttons look at it; the driver's other cases run in a race)
  void (*port)(GuestMem&);
  std::array<Region, 4> regions;
  unsigned regionCount;
  bool freeView = false;                                      // the case also prepares the free view 2's words (and runs the moderate domain only: in the wide one a generated loop of the arctangent does not end)
};

Case<In, std::uint32_t> makeCase(const Subject& s) {
  Case<In, std::uint32_t> c;
  c.name = s.name;
  for (unsigned i = 0; i < s.regionCount; ++i) c.regions.push_back(s.regions[i]);
  c.make_input = makeInput;
  c.prepare = [s](GuestMem& m, const In& in, std::uint64_t seed) { prepareMemory(m, in, seed, s.lookBackHeld, s.intro);
    if (s.freeView) prepareFreeView(m, in);
  };
  c.reference = [s](GuestMem& m, const In&) {
    runGenerated(m, s.generated, s.a0, s.a1, s.a2);
    return 0u;
  };
  c.port = [s](GuestMem& m, const In&) {
    s.port(m);
    return 0u;
  };
  c.out_equal = [](const std::uint32_t& a, const std::uint32_t& b) { return a == b; };
  c.describe_in = [](const In& in) {
    char b[160];
    std::snprintf(b, sizeof b, "flags=%08x f0..3=%08x %08x %08x %08x angles=%08x %08x %08x", in.flags, in.f[0], in.f[1], in.f[2], in.f[3], in.f[8], in.f[9], in.f[10]);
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

// 0x200F60 for the car of list place 0: the filter, the clock words and the pose.
void portFreeView(GuestMem& m) {
  sim::FreeViewCarState state = cm::readFreeViewState(m);
  sim::CameraState camera = cm::readState(m);
  const sim::FreeViewCarInput in = cm::readFreeViewInput(m, kCar, 0);
  const auto table = [&m](std::int32_t index) { return cm::readFloat(m, kAtanTableAddress + 4u * static_cast<std::uint32_t>(index)); };
  sim::stepFreeViewCar(state, camera, in, cm::readConstants(m), table);
  cm::writeFloat(m, cm::kFocal, camera.focal);
  cm::writeFloat(m, cm::kNear, camera.nearDistance);
  cm::writeFloat(m, cm::kFar, camera.farDistance);
  for (std::uint32_t i = 0; i < 4; ++i) {
    cm::writeFloat(m, cm::kAngles + 4 * i, (&camera.angles.x)[i]);
    cm::writeFloat(m, cm::kEye + 4 * i, (&camera.eye.x)[i]);
  }
  cm::writeFreeViewState(m, state);
}

// 0x200E28 for player 0: the buttons' words of the race (B14, B1C, B24).
void portButtons(GuestMem& m) {
  sim::CameraState camera = cm::readState(m);
  const sim::CameraInput in = cm::readInput(m, kCar);
  bool extraChase = false;   // the game's toggle never sets it
  sim::applyCameraButtons(camera, in, sim::ViewButtonRule::GameToggle, extraChase);
  m.write32(cm::kMode, static_cast<std::uint32_t>(camera.mode));
  m.write32(cm::kViewChanged, camera.viewChanged ? 1u : 0u);
  cm::writeFloat(m, cm::kLookingBack, camera.lookingBack ? 1.0f : 0.0f);
}

// 0x200518 for view 0, mode 0: the words every mode writes and the pose of the view from the car or of the look back.
void portView(GuestMem& m) {
  sim::CameraState camera = cm::readState(m);
  camera.mode = sim::kDriverCamera;
  const sim::CameraInput in = cm::readInput(m, kCar);
  sim::stepDriverView(camera, in, cm::readConstants(m));
  cm::writeFloat(m, cm::kFocal, camera.focal);
  cm::writeFloat(m, cm::kNear, camera.nearDistance);
  cm::writeFloat(m, cm::kFar, camera.farDistance);
  cm::writeVec4(m, cm::kAngles, camera.angles);
  cm::writeVec4(m, cm::kEye, camera.eye);
  m.write32(cm::kViewChanged, 0);
  m.write32(cm::kLookBackPose, camera.lookBackPose ? 1u : 0u);
}

// 0x220E10's world-to-view matrix, from the pose the memory holds.
void portWorldToView(GuestMem& m) { cm::writeMat4(m, cm::kWorldToView, sim::worldToView(cm::readVec4(m, cm::kAngles), cm::readVec4(m, cm::kEye))); }

// 0x2169E0 (0, 0), the race's branch: the listener's entry.
void portListener(GuestMem& m) {
  sim::ListenerPose listener;
  const sim::CameraInput in = cm::readInput(m, kCar);
  sim::storeListener(listener, in.car, cm::readVec4(m, cm::kAngles));
  cm::writeVec4(m, cm::kListenerPosition, listener.position);
  cm::writeVec4(m, cm::kListenerDirection, listener.direction);
  cm::writeVec4(m, cm::kListenerVelocity, listener.velocity);
  sim::PlayerSecondRecord spot{};
  sim::storeListenerWords(spot, static_cast<std::uint16_t>(in.car.node));
  writeHalf(m, cm::kListenerNode, spot.listenerNode);
  writeByte(m, cm::kListener, spot.listenerSet);
}

// The first input of a seed run on both sides, and every word of the compared regions that differs (the harness reports only that memory differs).
void explain(const Subject& s, std::uint64_t seed, Domain domain) {
  GuestMem ref, port;
  Rng rng(seed);
  const In in = makeInput(rng, domain);
  const std::uint64_t prepSeed = rng.u64();
  prepareMemory(ref, in, prepSeed, s.lookBackHeld, s.intro);
  prepareMemory(port, in, prepSeed, s.lookBackHeld, s.intro);
  if (s.freeView) {
    prepareFreeView(ref, in);
    prepareFreeView(port, in);
    std::printf("   scheme %u held %04x frame %08x counter %08x slot %u angle %08x cap %08x timeStep %08x\n", ref.read32(cm::kPadScheme), ref.read32(cm::kPadHeld) & 0xFFFF, ref.read32(cm::kFrameWord), ref.read32(cm::kFreeCarCounter),
                ref.read32(cm::kFreeCarSlot), ref.read32(cm::kFreeCarAngle), ref.read32(cm::kFreeCarCap), ref.read32(cm::kTimeStep));
    std::printf("   axis %04x words:", ref.read32(cm::kPadAxis) & 0xFFFF);
    for (std::uint32_t i = 0; i < 29; ++i) std::printf(" %08x", ref.read32(cm::kFreeCarWords + 4 * i));
    std::fflush(stdout);
    std::printf("\n");
  }
  runGenerated(ref, s.generated, s.a0, s.a1, s.a2);
  s.port(port);
  for (unsigned i = 0; i < s.regionCount; ++i)
    for (std::uint32_t at = s.regions[i].addr; at < s.regions[i].addr + s.regions[i].bytes; at += 4)
      if (ref.read32(at) != port.read32(at)) std::printf("   %s: %08x original %08x port %08x\n", s.name, at, ref.read32(at), port.read32(at));
}

// ---- The replay's free view 3 (0x21EFA8) and the two helpers of it no other case runs: 0x242038 (the place in a node's quad) and 0x21ED90 (the point on a node's edge) ----
// The inputs are built, not drawn from float bit patterns: a ring of 40 to 79 nodes on a circle with lane points at the road's width, a car near it, a pad and prior state words, so that 0x20AFB0 and
// 0x242038 see real geometry (a fuzzed float pattern would put every position outside every quad). The limits, all of the moderate domain only (no wide or full run: the sine and the arctangent of the
// generated code loop on huge angles, and a NaN or a negative root is a place the port has no rule for): angles within a few radians, a time step and a pad axis a game could give, node numbers of the
// ring (0x21ED90 and 0x21EFA8 read the node as it is; 0x242038 is given numbers outside the ring too, which it brings in), a positive node count of at least 40 (the walk of 0x20AFB0 reads nodes
// before the table on a shorter ring), no NaN. The data words are the stock ones for the wraps and the turn rates (their values are the game's, `FreeTrackConstants`), the scales are the game's
// near-by values, jittered. The lockstep over the recording is the check of the real data.
constexpr std::uint32_t kNodes = 0x1E40000, kSegments = 0x1E48000, kNodeBytes = 0x40, kSegmentBytes = 0x28;
constexpr std::uint32_t kNodeTablePointer = cm::kGlobalPointer - 0x591C, kSegmentTablePointer = cm::kGlobalPointer - 0x5920, kNodeCount = cm::kGlobalPointer - 0x592C;
constexpr std::uint32_t kLocateScale = cm::kGlobalPointer - 0x7B48, kLocateThreshold = cm::kGlobalPointer - 0x7B44, kAngleWraps = cm::kGlobalPointer - 0x7B34;   // the last: 0x20C790's pi, 2 pi, -pi, 2 pi
constexpr std::uint32_t kPlaceOut = 0x1E50100, kPlacePosition = 0x1E50200, kErrno = 0x1E50400, kScratchpadAddress = 0x70000000;

struct TrackIn {
  std::int32_t nodes = 40;
  float radius = 0, halfWidth = 0, nodeY = 0;
  float locateScale = 0, locateThreshold = 0, quadLaneScale = 0, edgeNegative = 0, edgePositive = 0, laneNegative = 0, lanePositive = 0;
  std::uint64_t courseSeed = 0;
  bool mirrored = false;   // the lane points run from the outside to the inside: the segment search (0x20E8F0) finds the strip a point is in only with this orientation; the other lays its test on the wedge across the centre (the mode 1 cases need it)
  // 0x242038 and 0x21ED90
  float placeX = 0, placeY = 0, placeZ = 0, placeW = 0;
  std::int32_t placeNode = 0, edgeNode = 0;
  float edgeFraction = 0, edgeLateral = 0;
  // 0x21EFA8: the car, the race, the prior state and the pad
  float carX = 0, carZ = 0, wheelFront = 0, wheelRear = 0, carFraction = 0;
  core::Vec4 body;
  std::int32_t carNode = 0;
  bool demo = false, cut = false;
  std::uint32_t demoWord = 0, reverseWord = 0;
  float timeStep = 0;
  float drift = 0, heading = 0, distance = 0, driftStep = 0, eyeX = 0, eyeY = 0, eyeZ = 0, eyeW = 0, pitch = 0, yaw = 0, anglesW = 0;
  std::int32_t idle = 0;
  std::array<std::uint32_t, 8> pad{};
};

float between(Rng& r, float lo, float hi) { return lo + (hi - lo) * (static_cast<float>(r.u32() >> 8) / 16777216.0f); }

// The ring's node k (modulo the count): a point on the circle, its height wavering about `nodeY`.
core::Vec4 ringPoint(const TrackIn& in, std::int32_t k) {
  const std::int32_t at = ((k % in.nodes) + in.nodes) % in.nodes;
  const double angle = 6.283185307179586 * at / in.nodes;
  return {static_cast<float>(in.radius * std::cos(angle)), static_cast<float>(in.nodeY + 3.0 * std::sin(0.7 * at)), static_cast<float>(in.radius * std::sin(angle)), 1.0f};
}
core::Vec4 ringOutward(const TrackIn& in, std::int32_t k) {
  const std::int32_t at = ((k % in.nodes) + in.nodes) % in.nodes;
  const double angle = 6.283185307179586 * at / in.nodes;
  return {static_cast<float>(std::cos(angle)), 0.0f, static_cast<float>(std::sin(angle)), 0.0f};
}
// A place between node k and the next, `fraction` along and `lateral` half widths across.
core::Vec4 ringPlace(const TrackIn& in, std::int32_t k, float fraction, float lateral) {
  const core::Vec4 a = ringPoint(in, k), b = ringPoint(in, k + 1), out = ringOutward(in, k);
  return {a.x + (b.x - a.x) * fraction + out.x * lateral * in.halfWidth, a.y + (b.y - a.y) * fraction, a.z + (b.z - a.z) * fraction + out.z * lateral * in.halfWidth, 1.0f};
}

TrackIn makeTrackInput(Rng& r, Domain) {
  TrackIn in;
  in.nodes = 40 + static_cast<std::int32_t>(r.below(40));
  in.radius = between(r, 300.0f, 3000.0f);
  in.halfWidth = between(r, 8.0f, 30.0f);
  in.nodeY = between(r, -20.0f, 20.0f);
  in.locateScale = 0.01f * between(r, 0.8f, 1.25f);
  in.locateThreshold = r.below(3) == 0 ? 0.0f : between(r, -50.0f, 50.0f);
  in.quadLaneScale = 0.16f * between(r, 0.8f, 1.25f);
  in.edgeNegative = 0.01f * between(r, 0.8f, 1.25f);
  in.edgePositive = 0.01f * between(r, 0.8f, 1.25f);
  in.laneNegative = 0.01f * between(r, 0.8f, 1.25f);
  in.lanePositive = 0.01f * between(r, 0.8f, 1.25f);
  in.courseSeed = r.u64();
  const std::int32_t k0 = static_cast<std::int32_t>(r.below(static_cast<std::uint32_t>(in.nodes)));
  const core::Vec4 place = ringPlace(in, k0, between(r, -0.2f, 1.2f), between(r, -1.4f, 1.4f));
  in.placeX = place.x * 16.0f;
  in.placeZ = place.z * 16.0f;
  in.placeY = between(r, -1000.0f, 1000.0f);
  in.placeW = between(r, -1000.0f, 1000.0f);
  in.placeNode = k0 + static_cast<std::int32_t>(r.below(3)) - 1 + (r.below(4) == 0 ? in.nodes * (static_cast<std::int32_t>(r.below(5)) - 2) : 0);
  in.edgeNode = static_cast<std::int32_t>(r.below(static_cast<std::uint32_t>(in.nodes)));
  in.edgeFraction = between(r, -0.3f, 1.3f);
  in.edgeLateral = r.below(8) == 0 ? (r.coin() ? 0.0f : -0.0f) : between(r, -1.5f, 1.5f);
  in.carNode = static_cast<std::int32_t>(r.below(static_cast<std::uint32_t>(in.nodes)));
  in.carFraction = r.below(4) == 0 ? between(r, -0.2f, 1.2f) : between(r, 0.0f, 1.0f);
  const core::Vec4 car = ringPlace(in, in.carNode, in.carFraction, between(r, -1.3f, 1.3f));
  in.carX = car.x + between(r, -0.5f, 0.5f);
  in.carZ = car.z + between(r, -0.5f, 0.5f);
  in.body = {in.carX * 16.0f + between(r, -3.0f, 3.0f), (car.y - between(r, 0.0f, 3.0f)) * 16.0f, in.carZ * 16.0f + between(r, -3.0f, 3.0f), between(r, -100.0f, 100.0f)};
  in.wheelFront = r.below(8) == 0 ? between(r, -5.0f, 5.0f) : between(r, 0.8f, 3.0f);
  in.wheelRear = r.below(8) == 0 ? between(r, -5.0f, 5.0f) : -between(r, 0.8f, 3.0f);
  in.demo = r.coin();
  in.demoWord = in.demo ? 8u : r.below(8);
  const std::uint32_t reverseWords[3] = {0u, 1u, 0x80000000u};
  in.reverseWord = reverseWords[r.below(3)];
  in.timeStep = r.below(8) == 0 ? 0.0f : between(r, 0.002f, 0.06f);
  in.cut = r.coin();
  in.drift = between(r, -4.0f, 4.0f);
  in.heading = between(r, -4.0f, 4.0f);
  in.distance = between(r, 0.5f, 15.0f);
  const float steps[4] = {0.0f, core::kPi / 1024.0f, -core::kPi / 1024.0f, between(r, -0.02f, 0.02f)};
  in.driftStep = steps[r.below(4)];
  in.eyeX = between(r, -3000.0f, 3000.0f);
  in.eyeZ = between(r, -3000.0f, 3000.0f);
  in.eyeY = r.below(4) == 0 ? between(r, -1000.0f, 1000.0f) : in.body.y + between(r, -60.0f, 20.0f);
  in.eyeW = between(r, -1000.0f, 1000.0f);
  in.pitch = r.below(4) == 0 ? between(r, -3.1f, 3.1f) : between(r, -1.2f, 1.2f);
  in.yaw = between(r, -4.0f, 4.0f);
  in.anglesW = between(r, -1000.0f, 1000.0f);
  switch (r.below(4)) {
    case 0: in.idle = 0; break;
    case 1: in.idle = 1; break;
    case 2: in.idle = 0x4B0; break;
    default: in.idle = static_cast<std::int32_t>(r.below(0x4B1)); break;
  }
  in.pad[3] = r.below(6);
  in.pad[4] = r.u32() & (r.coin() ? 0xFFFFu : 0xFFF3u);   // half the inputs hold neither turn button: the idle step
  in.pad[5] = r.u32();
  in.pad[6] = r.u32();
  in.pad[7] = r.below(4) == 0 ? 200u + 401u * r.below(1u << 20) : r.u32();   // an axis of 0 (h modulo 401 is 200) a quarter of the time
  return in;
}

// The words 0x21EFA8's data block holds at the stock values (the wraps and turn rates are the game's); the edge scales are the case's.
sim::FreeTrackConstants trackConstants(const TrackIn& in) {
  using core::kHalfPi;
  using core::kPi;
  using core::kTwoPi;
  sim::FreeTrackConstants k;
  const sim::TrackWrap turn{-kPi, kTwoPi, kPi, kTwoPi};
  k.edgeScaleNegative = in.edgeNegative;
  k.edgeScalePositive = in.edgePositive;
  k.focal = 530.0f;
  k.startSpread = kPi;
  k.driftStepPositive = kPi / 1024.0f;
  k.driftStepNegative = -kPi / 1024.0f;
  k.distanceScale = 1.02f;
  k.digitalRise = kPi / 128.0f;
  k.digitalFall = -kPi / 128.0f;
  k.stickRiseRate = kPi;
  k.stickFallRate = kPi;
  k.axisRate = kPi;
  k.axisUpper = kPi / 4.0f;
  k.axisLower = -kPi / 4.0f;
  k.driftStepAfterRise = kPi / 1024.0f;
  k.driftStepAfterFall = -kPi / 1024.0f;
  k.driftWrap = turn;
  k.headingTurnReverse = kHalfPi;
  k.headingTurnForward = kHalfPi;
  k.headingWrap = turn;
  k.aimedWrap = turn;
  k.followWrap = turn;
  k.followLimit = kHalfPi;
  k.followLimitNegative = -kHalfPi;
  k.smoothedWrap = turn;
  k.lateralLow = -0.98f;
  k.lateralHigh = 0.98f;
  k.demoAimLift = 4.8f;
  k.pitchFollowWrap = turn;
  k.pitchLimitNegative = -kPi / 8.0f;
  k.pitchSnapIn = kPi / 8.0f;
  k.pitchLimit = kPi / 8.0f;
  k.pitchWrap = turn;
  k.quadLaneScale = in.quadLaneScale;
  return k;
}

// The ring in the original's tables: the node records (the point and six lane points a record, the lanes' offsets across the road and a few units of height) and the segment records (the angle at +0x18, the road's heading, sometimes anything).
void writeTrackCourse(GuestMem& m, const TrackIn& in) {
  Rng r(in.courseSeed);
  m.write32(kNodeTablePointer, kNodes);
  m.write32(kSegmentTablePointer, kSegments);
  m.write32(kNodeCount, static_cast<std::uint32_t>(in.nodes));
  for (std::int32_t k = 0; k < in.nodes; ++k) {
    const std::uint32_t at = kNodes + kNodeBytes * static_cast<std::uint32_t>(k);
    const core::Vec4 point = ringPoint(in, k), out = ringOutward(in, k);
    cm::writeVec4(m, at, point);
    for (std::uint32_t lane = 0; lane < 6; ++lane) {
      const float across = (in.mirrored ? -in.halfWidth : in.halfWidth) * (-1.0f + 0.4f * static_cast<float>(lane));
      const auto raw = [](float v) { return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(v))) & 0xFFFFu; };
      m.write32(at + 16 + 8 * lane, raw(out.x * across / 0.01f) | (raw(between(r, -300.0f, 300.0f)) << 16));
      m.write32(at + 20 + 8 * lane, raw(out.z * across / 0.01f) | ((r.u32() & 0xFFFFu) << 16));
    }
    const double heading = std::atan2(-std::sin(6.283185307179586 * k / in.nodes), std::cos(6.283185307179586 * k / in.nodes));
    for (std::uint32_t word = 0; word < kSegmentBytes; word += 4) m.write32(kSegments + kSegmentBytes * static_cast<std::uint32_t>(k) + word, r.u32());
    cm::writeFloat(m, kSegments + kSegmentBytes * static_cast<std::uint32_t>(k) + 0x18, r.below(8) == 0 ? between(r, -3.1f, 3.1f) : static_cast<float>(heading) + between(r, -0.05f, 0.05f));
  }
}

sim::Course readTrackCourse(const GuestMem& m) {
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
    sim::CourseSegment segment{};
    segment.angle = cm::readFloat(m, kSegments + kSegmentBytes * n + 0x18);
    course.segments.push_back(segment);
  }
  return course;
}

void prepareTrack(GuestMem& m, const TrackIn& in, std::uint64_t seed) {
  Rng noise(seed);
  m.fill_noise(0x1DE0C00, 0x300, noise);
  m.fill_noise(kCar, kCarBytes, noise);
  m.fill_noise(kPlaceOut, 0x400, noise);
  m.fill_noise(kStack - 0x400, 0x400, noise);
  m.fill_noise(0x334A80, 0x40, noise);
  m.fill_noise(0x333B58, 0x10, noise);
  m.fill_noise(0x1DBFCE0, 0x100, noise);
  std::memset(g_scratchpad.data(), 0, g_scratchpad.size());
  writeTrackCourse(m, in);
  const sim::FreeTrackConstants k = trackConstants(in);
  const auto words = std::bit_cast<std::array<std::uint32_t, sizeof(sim::FreeTrackConstants) / 4>>(k);
  for (std::uint32_t i = 0; i < sim::kFreeTrackBlockWords; ++i) m.write32(cm::kFreeTrackBlock + 4 * i, words[i]);
  cm::writeFloat(m, cm::kFreeTrackQuadLaneScale, in.quadLaneScale);
  cm::writeFloat(m, kLocateScale, in.locateScale);
  cm::writeFloat(m, kLocateThreshold, in.locateThreshold);
  cm::writeFloat(m, cm::kLaneScaleNegative, in.laneNegative);
  cm::writeFloat(m, cm::kLaneScalePositive, in.lanePositive);
  const std::uint32_t pairs[4] = {0x40490FDBu, 0x40C90FDBu, 0xC0490FDBu, 0x40C90FDBu};   // 0x211C68's and 0x20C790's pi, two pi, -pi and two pi
  for (std::uint32_t i = 0; i < 4; ++i) {
    m.write32(cm::kGlobalPointer - 0x7A58 + 4 * i, pairs[i]);
    m.write32(kAngleWraps + 4 * i, pairs[i]);
  }
  for (std::uint32_t i = 0; i < core::trig_detail::kNpio2Hw.size(); ++i) m.write32(0x331438u + 4 * i, core::trig_detail::kNpio2Hw[i]);   // the sine's reduction table
  for (std::uint32_t i = 0; i < core::atan_detail::kHighBits.size(); ++i) m.write32(0x330D78u + 4 * i, core::atan_detail::kHighBits[i]);
  for (std::uint32_t i = 0; i < core::atan_detail::kLowBits.size(); ++i) m.write32(0x330D88u + 4 * i, core::atan_detail::kLowBits[i]);
  for (std::uint32_t i = 0; i < core::atan_detail::kCoefficientBits.size(); ++i) m.write32(0x330D98u + 4 * i, core::atan_detail::kCoefficientBits[i]);
  m.write32(0x331118u, 0x80000000u);   // the library's minus zero
  m.write32(0x331628u, 1u);            // its mode word: the game's data holds 1
  m.write32(0x3182CCu, kErrno);        // errno's cell
  preparePad(m, in.pad);
  // 0x242038 and 0x21ED90: the position quad (x, a y of noise, z, a w of noise).
  cm::writeVec4(m, kPlacePosition, {in.placeX, in.placeY, in.placeZ, in.placeW});
  // 0x21EFA8: the car, the hub, the clock, the state words and the camera block as the last tick left them.
  cm::writeVec4(m, kCar, in.body);
  cm::writeFloat(m, kCar + cm::kCarPosition, in.carX);
  cm::writeFloat(m, kCar + cm::kCarPosition + 8, in.carZ);
  cm::writeFloat(m, kCar + cm::kCarWheelFrontZ, in.wheelFront);
  cm::writeFloat(m, kCar + cm::kCarWheelRearZ, in.wheelRear);
  m.write32(kCar + cm::kCarNode, static_cast<std::uint32_t>(in.carNode));
  cm::writeFloat(m, kCar + cm::kCarFraction, in.carFraction);
  m.write32(cm::kAllCars, kCar);
  m.write32(cm::kRaceMode, in.demoWord);
  m.write32(cm::kReverse, in.reverseWord);
  cm::writeFloat(m, cm::kTimeStep, in.timeStep);
  sim::FreeViewTrackState state;
  state.drift = in.drift;
  state.heading = in.heading;
  state.idle = in.idle;
  state.distance = in.distance;
  state.driftStep = in.driftStep;
  cm::writeFreeTrackState(m, state);
  cm::writeFloat(m, cm::kAngles, in.pitch);
  cm::writeFloat(m, cm::kAngles + 4, in.yaw);
  cm::writeFloat(m, cm::kAngles + 12, in.anglesW);
  cm::writeFloat(m, cm::kEye, in.eyeX);
  cm::writeFloat(m, cm::kEye + 4, in.eyeY);
  cm::writeFloat(m, cm::kEye + 8, in.eyeZ);
  cm::writeFloat(m, cm::kEye + 12, in.eyeW);
}

// Runs a generated function with up to four integer arguments and two float ones (f12, f13).
void runGeneratedWith(GuestMem& m, void (*function)(uint8_t*, R5900Context*, PS2Runtime*), std::uint32_t a0, std::uint32_t a1, std::uint32_t a2, std::uint32_t a3, float f12, float f13) {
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
  ctx.f[13] = f13;
  function(m.base(), &ctx, &g_runtime);
  for (unsigned resumes = 0; resumes < kMaxResumes && ctx.pc != kReturnAddress; ++resumes) g_runtime.lookupFunction(ctx.pc)(m.base(), &ctx, &g_runtime);
}

void referencePlace(GuestMem& m, const TrackIn& in) { runGeneratedWith(m, sub_00242038_0x242038, kPlaceOut, kPlacePosition, static_cast<std::uint32_t>(in.placeNode), kScratchpadAddress, 0.0f, 0.0f); }
void portPlace(GuestMem& m, const TrackIn& in) {
  const sim::CoursePlace place = sim::coursePlaceOf(readTrackCourse(m), cm::readFloat(m, cm::kFreeTrackQuadLaneScale), cm::readVec4(m, kPlacePosition), in.placeNode);
  cm::writeFloat(m, kPlaceOut, place.fraction);
  cm::writeFloat(m, kPlaceOut + 8, place.lateral);
}

void referenceEdge(GuestMem& m, const TrackIn& in) { runGeneratedWith(m, sub_0021ED90_0x21ed90, kPlaceOut, static_cast<std::uint32_t>(in.edgeNode), 0, 0, in.edgeFraction, in.edgeLateral); }
void portEdge(GuestMem& m, const TrackIn& in) {
  const core::Vec4 point = sim::courseEdgePoint(readTrackCourse(m), cm::readFloat(m, cm::kFreeTrackBlock), cm::readFloat(m, cm::kFreeTrackBlock + 4), in.edgeFraction, in.edgeLateral, in.edgeNode);
  cm::writeFloat(m, kPlaceOut + 4, point.y);   // y and z only: the original's x lane adds a stack word nothing writes, and its w lane is no one's
  cm::writeFloat(m, kPlaceOut + 8, point.z);
}

void referenceTrack(GuestMem& m, const TrackIn& in) { runGeneratedWith(m, sub_0021EFA8_0x21efa8, 0, in.cut ? 1u : 0u, 0, 0, 0.0f, 0.0f); }
void portTrack(GuestMem& m, const TrackIn& in) {
  sim::FreeViewTrackState state = cm::readFreeTrackState(m);
  sim::CameraState camera = cm::readState(m);
  const sim::CameraConstants constants = cm::readConstants(m);
  sim::FreeViewTrackInput track;
  track.bodyPosition = cm::readVec4(m, kCar);
  track.carPosition = cm::readVec4(m, kCar + cm::kCarPosition);
  track.node = static_cast<std::int32_t>(m.read32(kCar + cm::kCarNode));
  track.fraction = cm::readFloat(m, kCar + cm::kCarFraction);
  track.wheelFrontZ = cm::readFloat(m, kCar + cm::kCarWheelFrontZ);
  track.wheelRearZ = cm::readFloat(m, kCar + cm::kCarWheelRearZ);
  track.demo = m.read32(cm::kRaceMode) == 8;
  track.reverse = m.read32(cm::kReverse) != 0;
  track.timeStep = cm::readFloat(m, cm::kTimeStep);
  track.pad = cm::readFreeViewPad(m);
  track.cut = in.cut;
  sim::stepFreeViewTrack(state, camera, track, constants, readTrackCourse(m), cm::readLocateConstants(m));
  cm::writeFloat(m, cm::kFocal, camera.focal);
  for (std::uint32_t i = 0; i < 3; ++i) {   // x, y and z: the w lanes are not written
    cm::writeFloat(m, cm::kAngles + 4 * i, (&camera.angles.x)[i]);
    cm::writeFloat(m, cm::kEye + 4 * i, (&camera.eye.x)[i]);
  }
  cm::writeFreeTrackState(m, state);
}

struct TrackSubject {
  const char* name;
  void (*reference)(GuestMem&, const TrackIn&);
  void (*port)(GuestMem&, const TrackIn&);
  std::vector<Region> regions;
};

Case<TrackIn, std::uint32_t> makeTrackCase(const TrackSubject& s) {
  Case<TrackIn, std::uint32_t> c;
  c.name = s.name;
  c.regions = s.regions;
  c.make_input = makeTrackInput;
  c.prepare = prepareTrack;
  c.reference = [s](GuestMem& m, const TrackIn& in) {
    s.reference(m, in);
    return 0u;
  };
  c.port = [s](GuestMem& m, const TrackIn& in) {
    s.port(m, in);
    return 0u;
  };
  c.out_equal = [](const std::uint32_t& a, const std::uint32_t& b) { return a == b; };
  c.describe_in = [](const TrackIn& in) {
    char b[300];
    std::snprintf(b, sizeof b, "nodes=%d placeNode=%d edgeNode=%d carNode=%d cut=%d demo=%d scheme=%u held=%04x idle=%d drift=%g heading=%g", in.nodes, in.placeNode, in.edgeNode, in.carNode, in.cut, in.demo, in.pad[3] % 6,
                  in.pad[4] & 0xFFFFu, in.idle, in.drift, in.heading);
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

// The first input of a seed run on both sides, and every word of the compared regions that differs.
void explainTrack(const TrackSubject& s, std::uint64_t seed) {
  GuestMem ref, port;
  Rng rng(seed);
  const TrackIn in = makeTrackInput(rng, Domain::Moderate);
  const std::uint64_t prepSeed = rng.u64();
  prepareTrack(ref, in, prepSeed);
  prepareTrack(port, in, prepSeed);
  g_runtime.violations = {};
  s.reference(ref, in);
  if (g_runtime.violations.count != 0) std::printf("   %s: %u violation(s), the first: %s at %08x\n", s.name, g_runtime.violations.count, g_runtime.violations.first_what, g_runtime.violations.first_address);
  g_runtime.violations = {};
  s.port(port, in);
  for (const Region& region : s.regions)
    for (std::uint32_t at = region.addr; at < region.addr + region.bytes; at += 4)
      if (ref.read32(at) != port.read32(at)) std::printf("   %s: %08x original %08x port %08x\n", s.name, at, ref.read32(at), port.read32(at));
}

// ---- The race camera's modes 1 to 3 of 0x200518 (the chase camera, the camera above the car, the mirror view) ----
// Inputs from `makeInput` (moderate only: a car's angles of a few radians, a position scale, the camera's angles before, the look-back word) and the words the modes read, made here from the input's `h`: the
// modes' data block at the executable's values jittered by up to 10% (a quarter of the time exactly stock), the pause words (frozen about a fifth of the time), the view-changed word, the chase filter (all four
// words, and view 1's, which must not change) and the stack word its vector add takes, mode 2's height word and held buttons. Mode 1 runs the ground test (0x20B4F8) on the made-up ring of the track cases: the car is put
// well inside a node's quad (a third to two thirds along, a third of a half width across) so that the probe point, 3.2 units from the car, is in a segment: the original loops for ever on a point in none. The corners
// kept in the frame record are valid entries (1 to 4), its depths and the rest are noise. What is compared: the camera block (focal, near, far), the angles and the eye (all lanes), the mode, view-changed, look-back
// and look-back-pose words, the filters of both views (all four words), mode 2's height word, and the whole frame record (0x150 bytes at +0x880 of the work record). Not compared: the search record at +0xB50 (the
// original's search writes a record the port keeps in a local one; every field is written before it is read, scratch-census.md), the rest of the stack and the work record, and the fourth lane of the
// frame record's first point (written by the generated code like the others, compared with them).
constexpr std::uint32_t kWorkRecord = 0x1E60000, kStackStaleWord = kStack - 0x120 + 0x2C;
constexpr std::uint32_t kStockBlock[46] = {
    0x44048000, 0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb, 0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb, 0x3e29fbe7, 0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb,
    0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb, 0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb, 0x402ccccd, 0x3e99999a, 0xbf99999a, 0x3fb33333, 0xbf99999a, 0x44048000,
    0x3fc90fdb, 0xbfc90fdb, 0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb, 0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb, 0x44048000, 0x3f99999a, 0x40490fdb, 0x40c90fdb,
    0xc0490fdb, 0x40c90fdb, 0x3eb33333, 0x44048000};   // 0x3326B4 .. 0x332768 in the executable

std::uint32_t g_referenceFound = 0;                       // the segment the generated search found in the last run of a chase case (the frame record's +0x30)
std::uint64_t g_chaseRuns = 0, g_chaseInCarsSegment = 0;   // how many of the chase runs found the car's own segment: the case must really test the probe in the car's quad

struct ModeSubject {
  const char* name;
  std::int32_t mode;
  bool lookBack;
  bool ring;                                                  // the chase camera's ground test needs the course
  std::array<Region, 9> regions;
  unsigned regionCount;
  int force = 0;                                              // 1: the view-changed word is set (the filter starts), 2: the pause freezes the filter; 0: both drawn
};

void prepareModeMemory(GuestMem& m, const In& in, std::uint64_t seed, const ModeSubject& s) {
  prepareMemory(m, in, seed, s.lookBack, false);
  Rng r((static_cast<std::uint64_t>(in.h[0]) << 32) | in.h[1]);
  r.u64();
  for (std::uint32_t i = 0; i < 46; ++i) {
    float value = f32_from_bits(kStockBlock[i]);
    if (r.below(4) != 0) value *= 1.0f + between(r, -0.1f, 0.1f);
    cm::writeFloat(m, cm::kRaceCameraBlock + 4 * i, value);
  }
  if (r.below(6) == 0) cm::writeFloat(m, cm::kRaceCameraBlock + 4 * 34, between(r, -1.0f, -0.1f));   // mode 2's roll bounds, which compare a zero: now and then a bound the zero is outside of
  if (r.below(6) == 0) cm::writeFloat(m, cm::kRaceCameraBlock + 4 * 36, between(r, 0.1f, 1.0f));
  cm::writeFloat(m, cm::kAboveHeight, between(r, 50.0f, 400.0f));
  if (s.ring) {   // the chase camera's angles before are the last tick's filter negated, within a turn: a frozen tick turns its offsets by them (a longer angle makes the sine's polynomial a stretch, and the probe leaves the segment)
    for (std::uint32_t i = 0; i < 3; ++i) cm::writeFloat(m, cm::kAngles + 4 * i, between(r, -3.1f, 3.1f));
  }
  writeHalf(m, cm::kPadHeld, r.u32());
  m.write32(cm::kPadsHeld, r.below(3) == 0 ? 1u + r.below(2) : 0u);
  m.write32(cm::kPausedTicks, r.below(5) - 1u);
  m.write32(cm::kViewChanged, r.below(3) == 0 ? 1u : 0u);
  if (s.force == 1) m.write32(cm::kViewChanged, 1u);
  if (s.force == 2) {
    m.write32(cm::kPadsHeld, 1u + r.below(2));
    m.write32(cm::kPausedTicks, 1u + r.below(3));
  }
  for (std::uint32_t i = 0; i < 8; ++i) cm::writeFloat(m, cm::kChaseFilter + 4 * i, between(r, -4.0f, 4.0f));
  cm::writeFloat(m, cm::kChaseFilter + 12, between(r, -4.0f, 4.0f));
  cm::writeFloat(m, cm::kChaseFilter + 28, between(r, -4.0f, 4.0f));
  cm::writeFloat(m, kStackStaleWord, between(r, -4.0f, 4.0f));
  cm::writeFloat(m, kCar + cm::kCarFootprintRear, -between(r, 2.0f, 2.6f));
  cm::writeFloat(m, kCar + cm::kCarFootprintFront, between(r, 2.0f, 2.6f));
  cm::writeFloat(m, kCar + cm::kCarLateral, between(r, -3.0f, 3.0f));
  if (!s.ring) return;
  TrackIn track;
  track.nodes = 40 + static_cast<std::int32_t>(r.below(40));
  track.radius = between(r, 300.0f, 3000.0f);
  track.halfWidth = between(r, 12.0f, 30.0f);
  track.nodeY = between(r, -20.0f, 20.0f);
  track.courseSeed = r.u64();
  track.mirrored = true;
  writeTrackCourse(m, track);
  const std::int32_t node = static_cast<std::int32_t>(r.below(static_cast<std::uint32_t>(track.nodes)));
  const core::Vec4 place = ringPlace(track, node, between(r, 0.33f, 0.67f), between(r, -0.33f, 0.33f));
  cm::writeFloat(m, kCar + cm::kCarPosition, place.x);
  cm::writeFloat(m, kCar + cm::kCarPosition + 4, place.y);
  cm::writeFloat(m, kCar + cm::kCarPosition + 8, place.z);
  m.write32(kCar + cm::kCarNode, static_cast<std::uint32_t>(node));
  cm::writeFloat(m, cm::kGlobalPointer - cm::kSearchScaleFromGp, 0.01f);
  cm::writeFloat(m, cm::kGlobalPointer - cm::kSearchThresholdFromGp, 0.0001f);
  cm::writeFloat(m, cm::kGlobalPointer - cm::kFrameQuadScaleFromGp, 0.01f);
  prepareMathTables(m);
  m.write32(cm::kWorkPointer, kWorkRecord);
  m.fill_noise(kWorkRecord + cm::kSearchInWorkRecord, 0x200, r);
  // The frame record's old words: moderate floats (the lanes the call keeps, like the w lanes, are then not saturated by the vector unit as a bit pattern of an Inf or a NaN would be), the integers of the quad's last corner small.
  for (std::uint32_t at = 0; at < 0x150; at += 4) cm::writeFloat(m, kWorkRecord + cm::kFrameInWorkRecord + at, between(r, -100.0f, 100.0f));
  for (std::uint32_t at = 0xF0; at <= 0xFC; at += 4) m.write32(kWorkRecord + cm::kFrameInWorkRecord + at, r.below(2001) - 1000u);
  m.write32(kWorkRecord + cm::kFrameInWorkRecord + 0x38, 1u + r.below(4));
  m.write32(kWorkRecord + cm::kFrameInWorkRecord + 0x3C, 1u + r.below(4));
  cm::writeFloat(m, kWorkRecord + cm::kFrameInWorkRecord + 0x20, between(r, -4.0f, 4.0f));
  cm::writeFloat(m, kWorkRecord + cm::kFrameInWorkRecord + 0x24, between(r, -4.0f, 4.0f));
}

void portMode(GuestMem& m, std::int32_t mode, bool ring) {
  sim::CameraState camera = cm::readState(m);
  sim::RaceCameraModeState modes = cm::readModeState(m);
  const sim::CameraInput in = cm::readInput(m, kCar);
  const sim::CameraConstants constants = cm::readConstants(m);
  // The two words of the original's memory the simulation has no model of: the V0 feeds them (the stack word, the frame record's old words).
  sim::RaceCameraUntracedWords untraced;
  untraced.chaseStackWord = cm::readFloat(m, kStackStaleWord);
  sim::Course course;
  sim::RaceCameraGround ground;
  if (ring) {
    course = readTrackCourse(m);
    ground = {.course = &course,
              .search = {cm::readFloat(m, cm::kGlobalPointer - cm::kSearchScaleFromGp), cm::readFloat(m, cm::kGlobalPointer - cm::kSearchThresholdFromGp)},
              .quadScale = cm::readFloat(m, cm::kGlobalPointer - cm::kFrameQuadScaleFromGp),
              .atanTable = &atanTable()};
    untraced.frameLeftover = cm::readFrameRecord(m, m.read32(cm::kWorkPointer) + cm::kFrameInWorkRecord);
  }
  const bool chaseRuns = mode == sim::kChaseCamera && !camera.lookingBack;
  const sim::CameraState before = camera;
  const sim::RaceCameraModeState modesBefore = modes;
  sim::stepCameraView(camera, in, constants, mode, {.state = modes, .ground = ground, .untraced = untraced});
  // The frame record the ground test leaves is in no record of ours (the next update clears it): the chase function again over the same inputs gives it (a pure function; the stage has just gone through it).
  sim::SegmentFrameRecord frame{};
  if (chaseRuns) {
    sim::ChaseFilter filter = modesBefore.chase;
    if (before.viewChanged) sim::startChaseFilter(filter, in.car.angles);
    const sim::ChaseInput chase{.car = in.car, .positionScale = in.positionScale, .frozen = sim::chaseFrozen(in.padsHeld, in.pausedTicks), .ground = ground, .untraced = untraced};
    frame = sim::chasePose(filter, before.angles, chase, constants.modes).frame;
  }
  cm::writeFloat(m, cm::kFocal, camera.focal);
  cm::writeFloat(m, cm::kNear, camera.nearDistance);
  cm::writeFloat(m, cm::kFar, camera.farDistance);
  cm::writeVec4(m, cm::kAngles, camera.angles);
  cm::writeVec4(m, cm::kEye, camera.eye);
  m.write32(cm::kViewChanged, 0);
  m.write32(cm::kLookBackPose, camera.lookBackPose ? 1u : 0u);
  cm::writeModeState(m, modes);
  if (chaseRuns) cm::writeFrameRecord(m, m.read32(cm::kWorkPointer) + cm::kFrameInWorkRecord, frame);
}

Case<In, std::uint32_t> makeModeCase(const ModeSubject& s) {
  Case<In, std::uint32_t> c;
  c.name = s.name;
  for (unsigned i = 0; i < s.regionCount; ++i) c.regions.push_back(s.regions[i]);
  c.make_input = makeInput;
  c.prepare = [s](GuestMem& m, const In& in, std::uint64_t seed) { prepareModeMemory(m, in, seed, s); };
  c.reference = [s](GuestMem& m, const In&) {
    runGenerated(m, sub_00200518_0x200518, static_cast<std::uint32_t>(s.mode), 0, 0);
    g_referenceFound = m.read32(kWorkRecord + cm::kFrameInWorkRecord + 0x30);
    return 0u;
  };
  c.port = [s](GuestMem& m, const In& in) {
    try {
      if (s.ring && s.mode == sim::kChaseCamera && !s.lookBack) {
        ++g_chaseRuns;
        if (g_referenceFound == m.read32(kCar + cm::kCarNode)) ++g_chaseInCarsSegment;
      }
      portMode(m, s.mode, s.ring);
    } catch (const sim::SimFault& fault) {   // a refusal of the stage is a hole in the case's domain (the original would loop or read garbage): say where
      std::printf("FAIL: %s: the port refused an input (%s): flags=%08x f0..3=%08x %08x %08x %08x\n", s.name, fault.what(), in.flags, in.f[0], in.f[1], in.f[2], in.f[3]);
      std::fflush(stdout);
      std::exit(2);
    }
    return 0u;
  };
  c.out_equal = [](const std::uint32_t& a, const std::uint32_t& b) { return a == b; };
  c.describe_in = [](const In& in) {
    char b[160];
    std::snprintf(b, sizeof b, "flags=%08x f0..3=%08x %08x %08x %08x angles=%08x %08x %08x", in.flags, in.f[0], in.f[1], in.f[2], in.f[3], in.f[8], in.f[9], in.f[10]);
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

// The words that differ at the input of iteration `iteration` of a seed run (`Report::first_failure_iteration`).
void explainMode(const ModeSubject& s, std::uint64_t seed, std::uint64_t iteration) {
  GuestMem ref, port;
  Rng rng(seed);
  In in = makeInput(rng, Domain::Moderate);
  std::uint64_t prepSeed = rng.u64();
  for (std::uint64_t i = 0; i < iteration; ++i) {
    in = makeInput(rng, Domain::Moderate);
    prepSeed = rng.u64();
  }
  prepareModeMemory(ref, in, prepSeed, s);
  prepareModeMemory(port, in, prepSeed, s);
  g_runtime.violations = {};
  runGenerated(ref, sub_00200518_0x200518, static_cast<std::uint32_t>(s.mode), 0, 0);
  if (g_runtime.violations.count != 0) std::printf("   %s: %u violation(s), the first: %s at %08x\n", s.name, g_runtime.violations.count, g_runtime.violations.first_what, g_runtime.violations.first_address);
  g_runtime.violations = {};
  portMode(port, s.mode, s.ring);
  for (unsigned i = 0; i < s.regionCount; ++i)
    for (std::uint32_t at = s.regions[i].addr; at < s.regions[i].addr + s.regions[i].bytes; at += 4)
      if (ref.read32(at) != port.read32(at)) std::printf("   %s: %08x original %08x port %08x\n", s.name, at, ref.read32(at), port.read32(at));
}

int g_failed = 0;
void expect(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++g_failed;
  }
}

}  // namespace

int main(int argc, char** argv) {
  std::uint64_t iterations = 20000;
  bool explainFirst = false;
  const char* only = nullptr;   // --only <text>: the cases whose name holds it
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--iterations") == 0 && i + 1 < argc) iterations = std::strtoull(argv[i + 1], nullptr, 10);
    if (std::strcmp(argv[i], "--explain") == 0) explainFirst = true;
    if (std::strcmp(argv[i], "--only") == 0 && i + 1 < argc) only = argv[i + 1];
  }
  std::printf("%s", kamata::v0::kProvenance);
  v4::registerCameraFunctions(g_runtime);
  g_runtime.setScratchpad(g_scratchpad.data());   // 0x242038 and 0x241EA8 use the scratchpad for temporaries
  GuestMem memRef, memPort;

  const std::array<Region, 4> buttonRegions{{{cm::kMode, 0x1C}, {}, {}, {}}};
  const std::array<Region, 4> poseRegions{{{cm::kFocal, 0x4}, {cm::kAngles, 0x20}, {}, {}}};
  const std::array<Region, 4> viewRegions{{{cm::kFocal, 0x28}, {cm::kAngles, 0x20}, {cm::kMode, 0x1C}, {}}};
  const std::array<Region, 4> matrixRegions{{{cm::kWorldToView, 0x40}, {}, {}, {}}};
  const std::array<Region, 4> freeViewRegions{{{cm::kFocal, 0x28}, {cm::kAngles, 0x20}, {cm::kFreeCarSlot, 0x20}, {}}};
  const std::array<Region, 4> listenerRegions{{{cm::kListener, 0x70}, {}, {}, {}}};

  const Subject subjects[] = {
      {"200E28 buttons", sub_00200E28_0x200e28, 0, 0, 0, false, true, portButtons, buttonRegions, 1},
      {"2001B8 driver's view pose", sub_002001B8_0x2001b8, kCar, 0, 0, false, false, portView, poseRegions, 2},
      {"200518 driver's view (2001B8)", sub_00200518_0x200518, 0, 0, 0, false, false, portView, viewRegions, 3},
      {"200518 look back (200338)", sub_00200518_0x200518, 0, 0, 0, true, false, portView, viewRegions, 3},
      {"220E10 world to view", sub_00220E10_0x220e10, cm::kFocal, cm::kAngles, 0, false, false, portWorldToView, matrixRegions, 1},
      {"2169E0 listener", sub_002169E0_0x2169e0, 0, 0, 0, false, false, portListener, listenerRegions, 1},
      {"200F60 free view 2 (201028)", sub_00200F60_0x200f60, 0, 0, 0, false, false, portFreeView, freeViewRegions, 3, true},
  };
  for (const Subject& s : subjects) {
    if (only != nullptr && std::string(s.name).find(only) == std::string::npos) continue;
    auto c = makeCase(s);
    const Report moderate = run(c, iterations, 1, Domain::Moderate, memRef, memPort);
    print(moderate);
    expect(moderate.ok(), s.name);
    if ((!moderate.ok() || std::getenv("CAMV0_ALWAYS_EXPLAIN")) && explainFirst) explain(s, 1, Domain::Moderate);
    if (s.freeView) continue;
    for (Domain d : {Domain::Wide, Domain::Full}) print(run(c, iterations, 2, d, memRef, memPort));  // counted, not required
  }
  // The free view 3 and its two helpers (moderate domain only: see the comment above `kNodes`).
  const TrackSubject trackSubjects[] = {
      {"242038 course place", referencePlace, portPlace, {{kPlaceOut, 0x10}}},
      {"21ED90 edge point (y, z)", referenceEdge, portEdge, {{kPlaceOut + 4, 8}}},
      {"21EFA8 free view 3", referenceTrack, portTrack, {{0x1DE0C00, 0x300}, {0x334A94, 0x10}, {0x333B60, 4}, {kCar, kCarBytes}}},
  };
  for (const TrackSubject& s : trackSubjects) {
    if (only != nullptr && std::string(s.name).find(only) == std::string::npos) continue;
    auto c = makeTrackCase(s);
    const Report moderate = run(c, iterations, 1, Domain::Moderate, memRef, memPort);
    print(moderate);
    expect(moderate.ok(), s.name);
    if ((!moderate.ok() || std::getenv("CAMV0_ALWAYS_EXPLAIN")) && explainFirst) explainTrack(s, 1);
  }
  // The race camera's modes 1 to 3 (moderate domain only: see the comment above `kWorkRecord`).
  // Everything the case seeds with noise and the modes might touch is compared, so that "nothing else changes" is checked: the whole camera block (the outputs and the words around them), the race words, the car, the
  // data words, the clock words, both views' chase filters and mode 2's height word; the chase case adds the frame record.
  const std::array<Region, 9> modeRegions{{{0x1DE0C00, 0x300}, {0x1DC0B00, 0x40}, {kCar, kCarBytes}, {0x332600, 0x200}, {0x334D40, 0x40}, {cm::kChaseFilter, 0x20}, {cm::kAboveHeight, 4}, {}, {}}};
  const std::array<Region, 9> chaseRegions{{{0x1DE0C00, 0x300}, {0x1DC0B00, 0x40}, {kCar, kCarBytes}, {0x332600, 0x200}, {0x334D40, 0x40}, {cm::kChaseFilter, 0x20}, {cm::kAboveHeight, 4}, {kWorkRecord + cm::kFrameInWorkRecord, 0x150}, {}}};
  const ModeSubject modeSubjects[] = {
      {"200518 mode 1 chase (20B4F8)", sim::kChaseCamera, false, true, chaseRegions, 8},
      {"200518 mode 1 view changed", sim::kChaseCamera, false, true, chaseRegions, 8, 1},
      {"200518 mode 1 pause freeze", sim::kChaseCamera, false, true, chaseRegions, 8, 2},
      {"200518 mode 1 look back (200338)", sim::kChaseCamera, true, false, modeRegions, 7},
      {"200518 mode 2 above the car", sim::kAboveCamera, false, false, modeRegions, 7},
      {"200518 mode 3 mirror view", sim::kMirrorCamera, false, false, modeRegions, 7},
  };
  for (const ModeSubject& s : modeSubjects) {
    if (only != nullptr && std::string(s.name).find(only) == std::string::npos) continue;
    auto c = makeModeCase(s);
    const Report moderate = run(c, iterations, 1, Domain::Moderate, memRef, memPort);
    print(moderate);
    expect(moderate.ok(), s.name);
    if (s.ring && s.mode == sim::kChaseCamera && !s.lookBack) {
      std::printf("   the generated search found the car's own segment in %llu of %llu runs\n", static_cast<unsigned long long>(g_chaseInCarsSegment), static_cast<unsigned long long>(g_chaseRuns));
      expect(g_chaseInCarsSegment == g_chaseRuns, "the chase case's probe point is in the car's segment");
      g_chaseRuns = g_chaseInCarsSegment = 0;
    }
    if ((!moderate.ok() || std::getenv("CAMV0_ALWAYS_EXPLAIN")) && explainFirst) explainMode(s, 1, moderate.first_failure_iteration);
  }
  std::printf(g_failed ? "%d check(s) failed\n" : "all V0 checks passed\n", g_failed);
  return g_failed ? 1 : 0;
}
