// V0 for the logo screen's logic (src/ui/logo, docs/behaviour/logo-screen.md 8): the generated functions of the game's logo (Fukami's `0x2B7D70` lerp, `0x2B7DA8` timer step, `0x2B7D48` group start,
// `0x2B7CC8` set-up of the timers, `0x2B8DE0` per-tick parts) compiled in place and run under Kamata's execution layer (tests/v0/ee), against `ui::scaledAbout`, `ui::DotCloud` and
// `ui::LogoParts`, on fuzzed dots, group starts and anchors. Built only with -DKAMATA_FUKAMI_DIR.
//
// Compared bit by bit: the lerp's x and y for both scales; after every tick the groups' states, timers and alphas, the two scale words, and the two points of every dot (the records'
// +0x30 and +0x40, x and y: the two other lanes are stack leftovers the game never reads); the parts' flags, counters, alphas, angles, depths and the cover's value.
// Not run: `0x2B8820` (the set-up) calls the display and matrix code; its result for the script's arguments (1, 2, 1) is written here from reading the code (docs 4.1), and the oracle's
// frames check it from the other side (ui_logo_disc). The float rules are the layer's `census::rule` on one side and plain float on the other, so on the moderate domain the two agree
// exactly and a difference is a porting error.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "ps2_runtime_macros.h"  // Kamata's layer, tests/v0/ee

#include "ui/logo/dot_cloud.h"
#include "ui/logo/parts.h"
#include "v0.h"

void sub_002B7CC8_0x2b7cc8(uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002B7D48_0x2b7d48(uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002B7D70_0x2b7d70(uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002B7DA8_0x2b7da8(uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002B8DE0_0x2b8de0(uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);

namespace {

using namespace kamata;
using namespace kamata::v0;

PS2Runtime g_rt;
int g_failed = 0;
std::uint64_t g_checks = 0;

constexpr std::uint32_t kGp = 0x00200000u;
constexpr std::uint32_t kObject = 0x00210000u;    // O: gp - 0x5DD0
constexpr std::uint32_t kDots = 0x00220000u;      // P: gp - 0x5DD4
constexpr std::uint32_t kScene = 0x00230000u;     // Q: gp - 0x5DCC
constexpr std::uint32_t kSource = 0x00240000u;    // the file's copy of the dots, 12 bytes each
constexpr std::uint32_t kRecords = 0x00250000u;   // the records, 0x60 bytes each
constexpr std::uint32_t kScratch = 0x00260000u;   // a vector pair for the lerp

constexpr float kPi = 3.14159265358979f;

void expect(bool ok, const char* what, std::uint64_t iteration, std::uint32_t extra = 0) {
  ++g_checks;
  if (!ok && g_failed < 20) std::printf("FAIL iteration %llu: %s (%u)\n", static_cast<unsigned long long>(iteration), what, extra);
  if (!ok) ++g_failed;
}

// One guest memory for the whole run (32 MiB is not made again per case): the window the fixture uses, and the globals below the global pointer, is cleared before each case.
GuestMem& freshMemory() {
  static GuestMem mem;
  std::memset(mem.base() + 0x001F0000u, 0, 0x00080000u);
  return mem;
}

void callGenerated(GuestMem& mem, void (*function)(uint8_t*, R5900Context*, PS2Runtime*), std::uint32_t a0 = 0) {
  R5900Context ctx;
  SET_GPR_U32(&ctx, 28, kGp);
  SET_GPR_U32(&ctx, 4, a0);
  SET_GPR_U32(&ctx, 29, 0x00280000u);   // the stack the generated code spills to
  SET_GPR_U32(&ctx, 31, 0x2B7000u);
  function(mem.base(), &ctx, &g_rt);
}

// ---- the lerp -----------------------------------------------------------------------------------------------------------------------------------------------------------
void lerpCases(Rng& rng) {
  for (std::uint64_t it = 0; it < 100000; ++it) {
    GuestMem& mem = freshMemory();
    const Domain domain = Domain::Moderate;
    const float px = f32_from_bits(gen_float_bits(rng, domain)), py = f32_from_bits(gen_float_bits(rng, domain));
    const float ax = f32_from_bits(gen_float_bits(rng, domain)), ay = f32_from_bits(gen_float_bits(rng, domain));
    const float s0 = f32_from_bits(gen_float_bits(rng, domain)), s1 = f32_from_bits(gen_float_bits(rng, domain));
    mem.writef(kScratch + 0x00, px);
    mem.writef(kScratch + 0x04, py);
    mem.writef(kScratch + 0x10, ax);
    mem.writef(kScratch + 0x14, ay);
    R5900Context ctx;
    SET_GPR_U32(&ctx, 4, kScratch + 0x20);
    SET_GPR_U32(&ctx, 5, kScratch + 0x30);
    SET_GPR_U32(&ctx, 6, kScratch + 0x00);
    SET_GPR_U32(&ctx, 7, kScratch + 0x10);
    ctx.f[12] = f32_from_bits(f32_bits(s0));
    ctx.f[13] = f32_from_bits(f32_bits(s1));
    sub_002B7D70_0x2b7d70(mem.base(), &ctx, &g_rt);
    const ui::ScaledPair pair = ui::scaledAbout({px, py}, {ax, ay}, s0, s1);
    expect(mem.read32(kScratch + 0x20) == f32_bits(pair.first.x) && mem.read32(kScratch + 0x24) == f32_bits(pair.first.y), "lerp first point", it);
    expect(mem.read32(kScratch + 0x30) == f32_bits(pair.second.x) && mem.read32(kScratch + 0x34) == f32_bits(pair.second.y), "lerp second point", it);
  }
}

// ---- the timers ---------------------------------------------------------------------------------------------------------------------------------------------------
struct Cloud {
  std::vector<ui::LogoDot> dots;
  ui::LogoConstants constants;
};

Cloud makeCloud(Rng& rng) {
  Cloud c;
  const unsigned count = 1 + rng.below(40);
  for (unsigned i = 0; i < count; ++i) {
    ui::LogoDot d;
    const std::int32_t chipX = static_cast<std::int32_t>(rng.below(65536)), chipY = static_cast<std::int32_t>(rng.below(65536));
    d.x = chipX - ui::kChipOffsetX;
    d.y = chipY - ui::kChipOffsetY - ui::kDotDrop;
    d.red = static_cast<std::uint8_t>(1 + rng.below(216));
    d.group = static_cast<std::uint8_t>(rng.below(6));
    c.dots.push_back(d);
  }
  c.constants.anchorY = 32000.0f + static_cast<float>(rng.below(1500));
  c.constants.expansion = 0.5f + static_cast<float>(rng.below(2000)) / 1000.0f;
  c.constants.partStartAngle = -kPi / 4.0f;
  c.constants.partSweepAngle = -kPi / 2.0f;
  c.constants.letterX = {197, 238, 289, 338, 382};
  c.constants.letterY = 201;
  return c;
}

// The game's memory for a cloud: the file's copy (with the offset and the drop), the records (state 3, the group), their end, and the object the set-up `0x2B7CC8` fills.
void writeCloud(GuestMem& mem, const Cloud& c) {
  mem.write32(kGp - 0x5DD0u, kObject);
  mem.write32(kGp - 0x5DD4u, kDots);
  mem.write32(kGp - 0x5DCCu, kScene);
  mem.writef(kGp - 0x6C1Cu, c.constants.anchorY);
  mem.writef(kGp - 0x6C18u, c.constants.expansion);
  mem.write32(kDots + 0, kSource);
  mem.write32(kDots + 4, kRecords);
  for (std::size_t i = 0; i < c.dots.size(); ++i) {
    mem.write32(kSource + 12 * static_cast<std::uint32_t>(i) + 4, static_cast<std::uint32_t>(c.dots[i].x + ui::kChipOffsetX));
    mem.write32(kSource + 12 * static_cast<std::uint32_t>(i) + 8, static_cast<std::uint32_t>(c.dots[i].y + ui::kChipOffsetY + ui::kDotDrop));
    const std::uint32_t record = kRecords + 0x60u * static_cast<std::uint32_t>(i);
    mem.write32(record + 0x18, 3);
    mem.write32(record + 0x50, c.dots[i].group);
  }
  mem.write32(kRecords + 0x60u * static_cast<std::uint32_t>(c.dots.size()) + 0x18, 0x80000000u);
  callGenerated(mem, sub_002B7CC8_0x2b7cc8);
}

void compareCloud(const GuestMem& mem, const ui::DotCloud& cloud, std::uint64_t it, const char* when) {
  for (std::size_t g = 0; g < 6; ++g) {
    expect(mem.read32(kObject + 0x60 + 4 * static_cast<std::uint32_t>(g)) == static_cast<std::uint32_t>(cloud.states()[g]), when, it, 1);
    expect(mem.read32(kObject + 0x78 + 4 * static_cast<std::uint32_t>(g)) == static_cast<std::uint32_t>(cloud.timers()[g]), when, it, 2);
  }
  expect(mem.read32(kObject + 0xA8) == f32_bits(cloud.scaleA()) && mem.read32(kObject + 0xAC) == f32_bits(cloud.scaleB()), when, it, 3);
  const auto& records = cloud.records();
  for (std::size_t i = 0; i < records.size(); ++i) {
    const std::uint32_t record = kRecords + 0x60u * static_cast<std::uint32_t>(i);
    expect(mem.read32(record + 0x30) == f32_bits(records[i].p1x) && mem.read32(record + 0x34) == f32_bits(records[i].p1y), when, it, 4);
    expect(mem.read32(record + 0x40) == f32_bits(records[i].p2x) && mem.read32(record + 0x44) == f32_bits(records[i].p2y), when, it, 5);
  }
  const auto alpha = cloud.streakAlpha();
  for (std::size_t g = 0; g < 6; ++g) expect(mem.read32(kObject + 0x90 + 4 * static_cast<std::uint32_t>(g)) == alpha[g], when, it, 6);
}

void timerCases(Rng& rng) {
  for (std::uint64_t it = 0; it < 4000; ++it) {
    const Cloud c = makeCloud(rng);
    GuestMem& mem = freshMemory();
    writeCloud(mem, c);
    ui::DotCloud cloud(c.dots, c.constants);
    compareCloud(mem, cloud, it, "after the set-up");
    for (unsigned tick = 0; tick < 130; ++tick) {
      if (rng.below(12) == 0) {
        const unsigned g = rng.below(5);
        callGenerated(mem, sub_002B7D48_0x2b7d48, g);
        cloud.startGroup(g);
      }
      callGenerated(mem, sub_002B7DA8_0x2b7da8);
      cloud.stepTimers();
      compareCloud(mem, cloud, it, "after a step");
    }
  }
}

// ---- the parts ----------------------------------------------------------------------------------------------------------------------------------------------------
// What `0x2B8820(1, 2, 1)` leaves in the scene object (read from the code): the flags 1, the counters -4 |i - 2|, the lengths 60, the alphas 0x80, the angles at the start angle, the
// depths -(60 - counter) / 2, kind 1, the tick 0 and the cover 0.
void writeParts(GuestMem& mem, const ui::LogoConstants& constants) {
  mem.writef(kGp - 0x6BFCu, constants.partSweepAngle);
  mem.write32(kScene + 4, 1);
  for (std::uint32_t i = 0; i < 5; ++i) {
    const std::int32_t counter = -4 * (static_cast<std::int32_t>(i) > 2 ? static_cast<std::int32_t>(i) - 2 : 2 - static_cast<std::int32_t>(i));
    mem.write32(kScene + 0xD8 + 4 * i, 1);
    mem.write32(kScene + 0xB0 + 4 * i, static_cast<std::uint32_t>(counter));
    mem.write32(kScene + 0xC4 + 4 * i, 60);
    mem.write32(kScene + 0xEC + 4 * i, 0x80);
    mem.writef(kScene + 0x10 + 0x10 * i, constants.partStartAngle);
    mem.writef(kScene + 0x68 + 0x10 * i, -static_cast<float>(60 - counter) * 0.5f);
  }
  mem.write32(kScene + 0x10C, 0);
  mem.write32(kScene + 0x110, 0);
}

std::uint32_t stageBits(ui::PartStage stage) {
  switch (stage) {
    case ui::PartStage::Waiting: return 1;
    case ui::PartStage::Turning: return 2;
    default: return 0xC;
  }
}

void partsCases(Rng& rng) {
  for (std::uint64_t it = 0; it < 200; ++it) {
    const Cloud c = makeCloud(rng);
    GuestMem& mem = freshMemory();
    writeCloud(mem, c);
    writeParts(mem, c.constants);
    ui::DotCloud cloud(c.dots, c.constants);
    ui::LogoParts parts(c.constants);
    for (std::uint32_t tick = 0; tick < 200; ++tick) {
      mem.write32(kScene + 0x10C, tick);
      callGenerated(mem, sub_002B8DE0_0x2b8de0);
      parts.step(cloud);
      parts.advanceTick();
      for (std::uint32_t i = 0; i < 5; ++i) {
        const auto& p = parts.parts()[i];
        expect((mem.read32(kScene + 0xD8 + 4 * i) & 0xF) == stageBits(p.stage), "part flags", it, i);
        expect(mem.read32(kScene + 0xB0 + 4 * i) == static_cast<std::uint32_t>(p.counter), "part counter", it, i);
        expect(mem.read32(kScene + 0xEC + 4 * i) == static_cast<std::uint32_t>(p.alpha), "part alpha", it, i);
        expect(mem.read32(kScene + 0x10 + 0x10 * i) == f32_bits(p.angle), "part angle", it, i);
        expect(mem.read32(kScene + 0x68 + 0x10 * i) == f32_bits(p.depth), "part depth", it, i);
      }
      expect(mem.read32(kScene + 0x110) == static_cast<std::uint32_t>(parts.cover()), "cover", it, tick);
      compareCloud(mem, cloud, it, "parts: the dots");
    }
  }
}

}  // namespace

int main() {
  Rng rng(0x10601060u);
  lerpCases(rng);
  timerCases(rng);
  partsCases(rng);
  std::printf("v0_logo: %llu comparisons, %d failed\n", static_cast<unsigned long long>(g_checks), g_failed);
  std::printf("violations of the layer: %u\n", g_rt.violations.count);
  return g_failed == 0 && g_rt.violations.count == 0 ? 0 : 1;
}
