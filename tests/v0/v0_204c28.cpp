// V0 proof on one real update-tree function: Fukami's generated
// sub_00204C28 (a leaf of func_2045E8), compiled in place from rrv-recomp and
// run under Kamata's own execution layer (tests/v0/ee), against a
// hand-written port, on fuzzed inputs. Built only with -DKAMATA_FUKAMI_DIR.
//
// What this proves and what it cannot: the reference and the port share their
// float rules (census::rule), so this finds porting errors (branches, delay
// slots, widths, extension, offsets) and not a wrong float rule. The layer's
// agreement with the earlier reference (Fukami's own runtime macros, rrv-recomp
// a8f9d66b23) is checked by the expected counts below, which are those the
// same seeds produced then.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>

#include "ps2_runtime_macros.h"  // Kamata's layer, tests/v0/ee

#include "core/hash.h"
#include "port_204c28.h"
#include "v0.h"
#include "v0_provenance.h"

void sub_00204C28_0x204c28(uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);

namespace {

using namespace kamata;
using namespace kamata::v0;

constexpr std::uint32_t kWindow = 0x00100000u;
constexpr std::uint32_t kWindowBytes = 0x200u;

struct In {
  std::uint32_t a0, a1;
  std::uint64_t a2;
  std::uint32_t f_a58, f_a78, f_b58, f_b78;  // the four floats read, as bits
};

PS2Runtime g_rt;

std::uint32_t pick_addr(Rng& r) {
  static const std::uint32_t kSeg[] = {0x00000000u, 0x80000000u, 0xA0000000u};
  return kSeg[r.below(3)] | (kWindow + 4u * r.below(0x40));
}

Case<In, std::uint32_t> make_case(const char* name,
                                  std::function<std::uint32_t(GuestMem&, const In&)> port) {
  Case<In, std::uint32_t> c;
  c.name = name;
  c.regions = {{kWindow, kWindowBytes}};
  c.make_input = [](Rng& r, Domain d) {
    In in{};
    in.a0 = pick_addr(r);
    in.a1 = r.below(8) == 0 ? in.a0 : pick_addr(r);  // sometimes the same record
    switch (r.below(4)) {
      case 0: in.a2 = 0; break;
      case 1: in.a2 = static_cast<std::uint64_t>(r.u32()) << 32; break;  // low half zero, still nonzero
      default: in.a2 = r.u64(); break;
    }
    in.f_a58 = gen_float_bits(r, d); in.f_a78 = gen_float_bits(r, d);
    in.f_b58 = gen_float_bits(r, d); in.f_b78 = gen_float_bits(r, d);
    return in;
  };
  c.prepare = [](GuestMem& m, const In& in, std::uint64_t seed) {
    Rng noise(seed);
    m.fill_noise(kWindow, kWindowBytes, noise);
    m.write32(in.a0 + 0x58u, in.f_a58); m.write32(in.a0 + 0x78u, in.f_a78);
    m.write32(in.a1 + 0x58u, in.f_b58); m.write32(in.a1 + 0x78u, in.f_b78);
  };
  c.reference = [](GuestMem& m, const In& in) {
    R5900Context ctx;
    SET_GPR_S32(&ctx, 4, static_cast<std::int32_t>(in.a0));
    SET_GPR_S32(&ctx, 5, static_cast<std::int32_t>(in.a1));
    SET_GPR_U64(&ctx, 6, in.a2);
    SET_GPR_U32(&ctx, 31, 0x2045F0u);
    sub_00204C28_0x204c28(m.base(), &ctx, &g_rt);
    return f32_bits(ctx.f[0]);
  };
  c.port = std::move(port);
  c.out_equal = [](const std::uint32_t& a, const std::uint32_t& b) { return a == b; };
  c.describe_in = [](const In& in) {
    char b[200];
    std::snprintf(b, sizeof b, "a0=%08x a1=%08x a2=%016llx a0[58]=%08x a0[78]=%08x a1[58]=%08x a1[78]=%08x",
                  in.a0, in.a1, static_cast<unsigned long long>(in.a2), in.f_a58, in.f_a78, in.f_b58, in.f_b78);
    return std::string(b);
  };
  c.describe_out = [](const std::uint32_t& o) { char b[32]; std::snprintf(b, sizeof b, "f0=%08x", o); return std::string(b); };
  c.take_violations = [] { const unsigned v = g_rt.violations.count; g_rt.violations = {}; return v; };
  return c;
}

constexpr std::uint64_t kDigestWide = 0xfb19a9e476997fbaull, kDigestFull = 0x841ecb91ec06cf1full;

int g_failed = 0;
void expect(bool ok, const char* what) {
  if (!ok) { std::printf("FAIL: %s\n", what); ++g_failed; }
}

}  // namespace

namespace kamata::v0 {
__declspec(noinline) float port_204c28_counting(const GuestMem& m, std::uint32_t a0, std::uint32_t a1, std::uint64_t a2) {
  return port_204c28<CountingOps>(m, a0, a1, a2);
}
}  // namespace kamata::v0

int main() {
  std::printf("%s", kamata::v0::kProvenance);
  GuestMem mem_ref, mem_port;
  constexpr std::uint64_t kIter = 200000;

  auto plain = make_case("204c28 plain port", [](GuestMem& m, const In& in) {
    return f32_bits(port_204c28<PlainOps>(m, in.a0, in.a1, in.a2));
  });
  auto rules = make_case("204c28 rule port", [](GuestMem& m, const In& in) {
    return f32_bits(port_204c28<RuleOps>(m, in.a0, in.a1, in.a2));
  });

  // 1. Plain float is exact where no rule can fire.
  {
    const Report r = run(plain, kIter, 1, Domain::Moderate, mem_ref, mem_port);
    print(r); expect(r.ok(), "plain port exact on moderate inputs");
  }
  // 2. The rule-exact port is exact on every bit pattern. (Both sides use
  //    census::rule, so this is a porting check, not a check of the rules.)
  for (Domain d : {Domain::Moderate, Domain::Wide, Domain::Full}) {
    const Report r = run(rules, kIter, 2, d, mem_ref, mem_port);
    print(r); expect(r.ok(), "rule port exact on every domain");
  }
  // 3. Plain float on wide and full inputs may differ, but only where the
  //    census counts an event for the same input.
  for (Domain d : {Domain::Wide, Domain::Full}) {
    std::uint64_t unexplained = 0, explained = 0, events_without_diff = 0;
    std::uint64_t digest = core::kFnvOffset;  // over every reference output, in order
    census::recorder().clear();
    auto observe = [&](const In& in, const std::uint32_t& ref, const std::uint32_t&, bool equal) {
      digest = core::fnv1a64(&ref, sizeof ref, digest);
      const std::uint64_t before = census::recorder().total();
      (void)port_204c28_counting(mem_port, in.a0, in.a1, in.a2);
      const bool fired = census::recorder().total() != before;
      if (!equal) (fired ? explained : unexplained)++;
      else if (fired) ++events_without_diff;
    };
    const Report r = run(plain, kIter, 3, d, mem_ref, mem_port, observe);
    print(r);
    std::printf("   plain differs from Fukami on %llu inputs, %llu of those with a census event, %llu without; "
                "%llu events on inputs where the results agree\n",
                static_cast<unsigned long long>(r.out_mismatches), static_cast<unsigned long long>(explained),
                static_cast<unsigned long long>(unexplained), static_cast<unsigned long long>(events_without_diff));
    expect(unexplained == 0, "every plain-float difference is explained by a census event");
    expect(r.out_mismatches > 0, "wide and full inputs reach a rule");
    std::printf("   reference output digest %016llx\n", static_cast<unsigned long long>(digest));
    // Expected values: what these seeds produced against Fukami's own runtime
    // macros (rrv-recomp a8f9d66b23, 2026-11-01); the digest is this layer's
    // own baseline for later edits to it.
    const bool wide = d == Domain::Wide;
    expect(r.out_mismatches == (wide ? 9u : 73713u) && events_without_diff == (wide ? 3u : 12155u),
           "same counts as the earlier reference");
    expect(digest == (wide ? kDigestWide : kDigestFull), "reference output digest unchanged");
    expect(r.memory_mismatches == 0 && r.violations == 0, "no memory difference, no access outside RAM");

    if (d == Domain::Full) {
      const auto resolve = census::make_nearest_resolver(
          {{reinterpret_cast<std::uintptr_t>(&port_204c28_counting), "port_204c28 (proof port)"}});
      const auto rows = census::build_table(census::recorder(), resolve);
      std::printf("census table over the full-domain run:\n");
      census::write_table(std::cout, rows);
      expect(!rows.empty() && rows.front().function == "port_204c28 (proof port)", "census sites resolve to the port");
    }
  }
  // 4. The harness notices a wrong port.
  {
    auto wrong = make_case("204c28 wrong port", [](GuestMem& m, const In& in) {
      return f32_bits(port_204c28<PlainOps>(m, in.a0, in.a1, in.a2) + 0.25f);
    });
    const Report r = run(wrong, 1000, 4, Domain::Moderate, mem_ref, mem_port);
    print(r); expect(r.out_mismatches == 596, "a deliberately wrong port is reported, same count as before");
  }
  std::printf(g_failed ? "%d check(s) failed\n" : "all V0 checks passed\n", g_failed);
  return g_failed ? 1 : 0;
}
