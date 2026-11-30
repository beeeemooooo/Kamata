// V0 harness self-test. Needs no Fukami and no disc: the "generated" function
// here is a synthetic one written in the style of the recompiler's output,
// against a stand-in context and runtime (guest_shim.h). It proves the harness
// finds matches, wrong outputs, stray writes and accesses outside RAM.
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "guest_shim.h"
#include "v0.h"
#include "check.h"

using namespace kamata::v0;

int g_failures = 0;

namespace {

constexpr std::uint32_t kWindow = 0x00200000u;
constexpr std::uint32_t kWindowBytes = 0x100u;

// Synthetic function: a0 points at {float x; float y; u32 mode; u32 out}.
// mode & 1 -> f0 = x * y, else f0 = x + y; out = bits(f0); mode & 2 -> also
// loads from a0 + 0x10000000 through the slow path (outside plain RAM).
void synthetic(uint8_t* rdram, GuestContext* ctx, GuestRuntime* runtime) {
  const uint32_t a0 = static_cast<uint32_t>(_mm_cvtsi128_si32(ctx->r[4]));
  auto rd = [&](uint32_t addr) {
    uint32_t v;
    if (GuestRuntime::is_special_address(addr)) return runtime->load32(addr);
    std::memcpy(&v, rdram + (addr & kGuestRamMask), 4);
    return v;
  };
  float x, y;
  uint32_t t = rd(a0), u = rd(a0 + 4), mode = rd(a0 + 8);
  std::memcpy(&x, &t, 4); std::memcpy(&y, &u, 4);
  if (mode & 2u) (void)rd(a0 + 0x10000000u);
  ctx->f[0] = (mode & 1u) ? x * y : x + y;
  uint32_t out;
  std::memcpy(&out, &ctx->f[0], 4);
  std::memcpy(rdram + ((a0 + 12) & kGuestRamMask), &out, 4);
}

struct In { std::uint32_t a0, x, y, mode; };

GuestRuntime g_rt;

Case<In, std::uint32_t> make_case(std::function<std::uint32_t(GuestMem&, const In&)> port, bool reference_strays) {
  Case<In, std::uint32_t> c;
  c.name = "synthetic";
  c.regions = {{kWindow, kWindowBytes}};
  c.make_input = [reference_strays](Rng& r, Domain d) {
    In in{};
    in.a0 = kWindow + 16u * r.below(8);
    in.x = gen_float_bits(r, d); in.y = gen_float_bits(r, d);
    in.mode = (r.below(2)) | (reference_strays && r.below(4) == 0 ? 2u : 0u);
    return in;
  };
  c.prepare = [](GuestMem& m, const In& in, std::uint64_t seed) {
    Rng n(seed);
    m.fill_noise(kWindow, kWindowBytes, n);
    m.write32(in.a0, in.x); m.write32(in.a0 + 4, in.y); m.write32(in.a0 + 8, in.mode);
  };
  c.reference = [](GuestMem& m, const In& in) {
    GuestContext ctx;
    ctx.r[4] = _mm_cvtsi32_si128(static_cast<int>(in.a0));
    synthetic(m.base(), &ctx, &g_rt);
    return f32_bits(ctx.f[0]);
  };
  c.port = std::move(port);
  c.out_equal = [](const std::uint32_t& a, const std::uint32_t& b) { return a == b; };
  c.describe_in = [](const In& in) { char b[96]; std::snprintf(b, sizeof b, "a0=%08x x=%08x y=%08x mode=%u", in.a0, in.x, in.y, in.mode); return std::string(b); };
  c.describe_out = [](const std::uint32_t& o) { char b[24]; std::snprintf(b, sizeof b, "%08x", o); return std::string(b); };
  c.take_violations = [] { const unsigned v = g_rt.violations.special_accesses; g_rt.violations = {}; return v; };
  return c;
}

// The port: same maths in plain float, result also stored at a0 + 12.
std::uint32_t port_good(GuestMem& m, const In& in) {
  const float x = f32_from_bits(in.x), y = f32_from_bits(in.y);
  const float r = (in.mode & 1u) ? x * y : x + y;
  m.writef(in.a0 + 12, r);
  return f32_bits(r);
}

void test_rng_and_domains() {
  // xorshift64* from seed 1: first outputs computed independently (Python).
  Rng r(1);
  CHECK(r.u64() == 0x47E4CE4B896CDD1Dull);
  CHECK(r.u64() == 0xABCFA6A8E079651Dull);
  Rng a(99), b(99);
  for (int i = 0; i < 100; ++i) CHECK(a.u64() == b.u64());

  Rng g(5);
  unsigned denorm = 0, inf = 0, nan = 0, zero = 0;
  for (int i = 0; i < 20000; ++i) {
    const std::uint32_t m = gen_float_bits(g, Domain::Moderate);
    const std::uint32_t e = (m >> 23) & 0xFF;
    CHECK(e >= 127 - 40 && e <= 127 + 40);
    const std::uint32_t w = gen_float_bits(g, Domain::Wide);
    CHECK(((w >> 23) & 0xFF) != 0 && ((w >> 23) & 0xFF) != 0xFF);
    const std::uint32_t f = gen_float_bits(g, Domain::Full);
    const std::uint32_t fe = (f >> 23) & 0xFF, fm = f & 0x7FFFFF;
    if (fe == 0 && fm) ++denorm;
    if (fe == 0xFF && !fm) ++inf;
    if (fe == 0xFF && fm) ++nan;
    if ((f & 0x7FFFFFFF) == 0) ++zero;
  }
  CHECK(denorm > 100 && inf > 100 && nan > 100 && zero > 100);
}

void test_harness() {
  GuestMem ref_mem, port_mem;
  {
    auto c = make_case(port_good, false);
    const Report r = run(c, 5000, 11, Domain::Full, ref_mem, port_mem);
    print(r);
    CHECK(r.ok());
    CHECK(r.iterations == 5000);
  }
  {  // wrong output: reported, with the input in the first failure
    auto c = make_case([](GuestMem& m, const In& in) { const std::uint32_t o = port_good(m, in); return o ^ 1u; }, false);
    const Report r = run(c, 1000, 12, Domain::Moderate, ref_mem, port_mem);
    CHECK(r.out_mismatches > 0);
    CHECK(r.first_failure.find("a0=") != std::string::npos && r.first_failure.find("seed 12") != std::string::npos);
  }
  {  // a stray write outside the declared output: memory mismatch
    auto c = make_case([](GuestMem& m, const In& in) { const std::uint32_t o = port_good(m, in); m.write32(kWindow + 0x80, 0xDEADBEEFu); return o; }, false);
    const Report r = run(c, 1000, 13, Domain::Moderate, ref_mem, port_mem);
    CHECK(r.memory_mismatches > 0 && r.out_mismatches == 0);
  }
  {  // a port that forgets the store the original makes
    auto c = make_case([](GuestMem& m, const In& in) { const std::uint32_t o = port_good(m, in); m.write32(in.a0 + 12, 0); return o; }, false);
    const Report r = run(c, 1000, 14, Domain::Moderate, ref_mem, port_mem);
    CHECK(r.memory_mismatches > 0);
  }
  {  // the reference leaves plain RAM: counted as violations
    auto c = make_case(port_good, true);
    const Report r = run(c, 2000, 15, Domain::Moderate, ref_mem, port_mem);
    CHECK(r.violations > 0 && r.violations < r.iterations);
  }
  {  // same seed, same run
    auto c1 = make_case(port_good, true), c2 = make_case(port_good, true);
    const Report a = run(c1, 500, 16, Domain::Full, ref_mem, port_mem);
    const Report b = run(c2, 500, 16, Domain::Full, ref_mem, port_mem);
    CHECK(a.violations == b.violations && a.out_mismatches == b.out_mismatches);
  }
  {  // the observer sees every iteration
    auto c = make_case(port_good, false);
    std::uint64_t seen = 0;
    run<In, std::uint32_t>(c, 100, 17, Domain::Wide, ref_mem, port_mem,
                           [&](const In&, const std::uint32_t&, const std::uint32_t&, bool) { ++seen; });
    CHECK(seen == 100);
  }
}

void test_guest_mem() {
  GuestMem m;
  m.write32(0x00100000u, 0x11223344u);
  CHECK(m.read32(0x80100000u) == 0x11223344u);   // KSEG0 mirror
  CHECK(m.read32(0xA0100000u) == 0x11223344u);   // KSEG1 mirror
  m.writef(0x00100010u, 0.5f);
  CHECK(m.readf(0x00100010u) == 0.5f);
  GuestMem n;
  CHECK(m.region_equal(n, 0x00300000u, 64));
  CHECK(!m.region_equal(n, 0x00100000u, 64));
  CHECK(!GuestRuntime::is_special_address(0x00100000u) && !GuestRuntime::is_special_address(0x80100000u) &&
        !GuestRuntime::is_special_address(0xA0100000u));
  CHECK(GuestRuntime::is_special_address(0x10001000u) && GuestRuntime::is_special_address(0x70000000u) &&
        GuestRuntime::is_special_address(0xFFFF0000u));
}

}  // namespace

int main() {
  test_rng_and_domains();
  test_guest_mem();
  test_harness();
  if (g_failures) { std::printf("%d check(s) failed\n", g_failures); return 1; }
  std::printf("all V0 self-tests passed\n");
  return 0;
}
