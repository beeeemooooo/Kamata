// Unit tests of the float census helpers (tools/census): the rule functions
// against the table of plan 6.1, the counting variants against their records.
// Not checked here: agreement with Fukami's own helper bodies. That check
// existed in an opt-in build and was dropped by the owner's ruling (2026-11-01).
#include <climits>
#include <cstdint>
#include <cstdio>
#include <sstream>

#include "census/census.h"
#include "census/fp_rules.h"
#include "check.h"

namespace R = kamata::census::rule;
namespace C = kamata::census;

int g_failures = 0;

#if defined(_MSC_VER)
#define NOINLINE __declspec(noinline)
#else
#define NOINLINE __attribute__((noinline))
#endif

static float F(std::uint32_t u) { return R::from_bits(u); }
static std::uint32_t B(float f) { return R::bits(f); }

static const std::uint32_t kFmax = 0x7F7FFFFFu, kNegFmax = 0xFF7FFFFFu;
static const std::uint32_t kDenorm = 0x00000001u, kInf = 0x7F800000u, kNan = 0x7FC00000u;

static void test_cop1_rules() {
  // add, sub, mul: operands flushed, results saturated.
  CHECK(B(R::cop1_add(F(kDenorm), 1.0f)) == B(1.0f));            // denormal operand reads as 0
  CHECK(B(R::cop1_add(F(kInf), 1.0f)) == kFmax);                  // Inf operand reads as Fmax
  CHECK(B(R::cop1_add(F(kFmax), F(kFmax))) == kFmax);             // overflow saturates
  CHECK(B(R::cop1_sub(F(kNegFmax), F(kFmax))) == kNegFmax);
  CHECK(B(R::cop1_mul(F(kNan), 2.0f)) == kFmax);
  CHECK(B(R::cop1_mul(F(0x00800000u), 0.5f)) == 0u);              // denormal result -> +0
  CHECK(B(R::cop1_mul(F(0x80800000u), 0.5f)) == 0x80000000u);     // -> -0
  CHECK(B(R::cop1_add(2.0f, 3.0f)) == B(5.0f));
  // div: zero or denormal divisor.
  CHECK(B(R::cop1_div(1.0f, 0.0f)) == kFmax);
  CHECK(B(R::cop1_div(-1.0f, 0.0f)) == kNegFmax);
  CHECK(B(R::cop1_div(1.0f, F(0x80000000u))) == kNegFmax);        // -0 divisor
  CHECK(B(R::cop1_div(1.0f, F(kDenorm))) == kFmax);
  CHECK(B(R::cop1_div(0.0f, 0.0f)) == kFmax);
  CHECK(B(R::cop1_div(6.0f, 3.0f)) == B(2.0f));
  // sqrt.
  CHECK(B(R::cop1_sqrt(-4.0f)) == B(2.0f));
  CHECK(B(R::cop1_sqrt(F(kDenorm))) == 0u);
  CHECK(B(R::cop1_sqrt(F(0x80000001u))) == 0x80000000u);
  CHECK(B(R::cop1_sqrt(9.0f)) == B(3.0f));
  // cvt.w.s: truncate, saturate by sign.
  CHECK(R::cop1_cvt_w_s(3.9f) == 3 && R::cop1_cvt_w_s(-3.9f) == -3);
  CHECK(R::cop1_cvt_w_s(3.0e9f) == INT_MAX && R::cop1_cvt_w_s(-3.0e9f) == INT_MIN);
  CHECK(R::cop1_cvt_w_s(2147483520.0f) == 2147483520);
  CHECK(R::cop1_cvt_w_s(F(kNan)) == INT_MAX && R::cop1_cvt_w_s(F(0xFFC00000u)) == INT_MIN);
  CHECK(R::cop1_cvt_w_s(F(kInf)) == INT_MAX);
  // compares use the flushed operands.
  CHECK(R::cop1_c_eq(F(kDenorm), 0.0f));
  CHECK(R::cop1_c_eq(F(kInf), F(kFmax)));
  CHECK(!R::cop1_c_lt(F(kNan), F(kFmax)) && R::cop1_c_le(F(kNan), F(kFmax)));
  CHECK(R::cop1_c_lt(1.0f, 2.0f) && !R::cop1_c_lt(2.0f, 1.0f));
}

static void test_cop2_rules() {
  CHECK(B(R::cop2_clamp(F(kInf))) == kFmax && B(R::cop2_clamp(F(0xFF800000u))) == kNegFmax);
  CHECK(B(R::cop2_clamp(F(kNan))) == kFmax);
  CHECK(B(R::cop2_clamp(F(kDenorm))) == kDenorm);                 // no denormal flush in COP2
  CHECK(B(R::cop2_add(F(kDenorm), 0.0f)) == kDenorm);
  CHECK(B(R::cop2_mul(F(kFmax), 2.0f)) == kFmax);
  CHECK(B(R::cop2_sub(1.0f, F(kInf))) == (B(1.0f - F(kFmax))));
  CHECK(B(R::cop2_div(1.0f, 0.0f)) == kFmax);
  CHECK(B(R::cop2_div(-1.0f, 0.0f)) == kNegFmax);
  CHECK(B(R::cop2_div(-1.0f, F(0x80000000u))) == kFmax);          // signs xor
  CHECK(B(R::cop2_div(6.0f, 3.0f)) == B(2.0f));
  // max and min: signed compare of the bits, reversed when both are negative.
  CHECK(B(R::cop2_max(0.0f, F(0x80000000u))) == 0u);
  CHECK(B(R::cop2_min(0.0f, F(0x80000000u))) == 0x80000000u);
  CHECK(R::cop2_max(-1.0f, -2.0f) == -1.0f && R::cop2_min(-1.0f, -2.0f) == -2.0f);
  CHECK(R::cop2_max(1.0f, 2.0f) == 2.0f && R::cop2_min(1.0f, 2.0f) == 1.0f);
  // ftoi.
  CHECK(R::cop2_ftoi(1.5f, 1.0f) == 1 && R::cop2_ftoi(-1.5f, 1.0f) == -1);
  CHECK(R::cop2_ftoi(1.5f, 4096.0f) == 6144);
  CHECK(R::cop2_ftoi(1.0e10f, 1.0f) == INT_MAX && R::cop2_ftoi(-1.0e10f, 1.0f) == INT_MIN);
  CHECK(R::cop2_ftoi(F(kNan), 1.0f) == INT_MAX);
}

// Two call sites in two functions (kept apart by distinct maths).
static volatile float g_sink;
NOINLINE static void site_a(float x) { g_sink = C::cop1_add(x, 1.0f); }
NOINLINE static void site_b(float x) { g_sink = C::cop1_mul(x, 3.0f); }

static void test_counting() {
  C::Recorder& rec = C::recorder();
  rec.clear();

  // No event when the rule agrees with plain float.
  CHECK(B(C::cop1_add(2.0f, 3.0f)) == B(5.0f));
  CHECK(rec.total() == 0);

  // One event per differing call, and the helper returns the rule result.
  CHECK(B(C::cop1_add(F(kInf), 1.0f)) == kFmax);
  CHECK(rec.total() == 1);
  CHECK(B(C::cop1_div(1.0f, 0.0f)) == kFmax);
  CHECK(rec.total() == 2);
  CHECK(C::cop1_cvt_w_s(3.0e9f) == INT_MAX && rec.total() == 3);
  CHECK(C::cop1_cvt_w_s(3.5f) == 3 && rec.total() == 3);
  CHECK(C::cop1_c_eq(F(kDenorm), 0.0f) && rec.total() == 4);       // plain says 1e-45 != 0
  CHECK(B(C::cop2_max(0.0f, F(0x80000000u))) == 0u);
  CHECK(rec.total() == 5);                                         // the plain lane compare gives -0
  rec.clear();

  // Sites: two call sites, one called twice.
  site_a(F(kInf)); site_a(F(kInf)); site_b(F(kInf));
  CHECK(rec.total() == 3);
  CHECK(rec.counts().size() == 2);
  std::uint64_t seen[2] = {0, 0}; int i = 0;
  for (const auto& kv : rec.counts()) { seen[i++ % 2] = kv.second; }
  CHECK((seen[0] == 2 && seen[1] == 1) || (seen[0] == 1 && seen[1] == 2));

  // The table folds sites by (rule, function); a fake resolver names them.
  const auto resolver = C::make_nearest_resolver({
      {reinterpret_cast<std::uintptr_t>(&site_a), "func_site_a"},
      {reinterpret_cast<std::uintptr_t>(&site_b), "func_site_b"}});
  const auto rows = C::build_table(rec, resolver);
  CHECK(rows.size() == 2);
  std::uint64_t total = 0;
  for (const auto& r : rows) total += r.count;
  CHECK(total == 3);
  bool found_a = false, found_b = false;
  for (const auto& r : rows) {
    if (r.function == "func_site_a") { found_a = true; CHECK(r.rule == "cop1.add" && r.count == 2 && r.sites == 1); }
    if (r.function == "func_site_b") { found_b = true; CHECK(r.rule == "cop1.mul" && r.count == 1 && r.sites == 1); }
  }
  CHECK(found_a && found_b);

  // A fake resolver that merges both sites into one function folds the rows
  // by rule, with the site count preserved.
  const auto merged = C::build_table(rec, [](std::uintptr_t) { return std::string("func_x"); });
  CHECK(merged.size() == 2 && merged[0].function == "func_x" && merged[0].sites == 1);

  std::ostringstream os;
  C::write_table(os, rows);
  const std::string text = os.str();
  CHECK(text.rfind("rule\tfunction\tsites\tcount\n", 0) == 0);
  CHECK(text.find("cop1.add\tfunc_site_a\t1\t2\n") != std::string::npos);
  CHECK(text.find("cop1.mul\tfunc_site_b\t1\t1\n") != std::string::npos);
}

static void test_resolver() {
  const auto r = C::make_nearest_resolver({{200, "b"}, {100, "a"}, {300, "c"}});
  CHECK(r(99) == "?");
  CHECK(r(100) == "a" && r(199) == "a");
  CHECK(r(200) == "b" && r(299) == "b");
  CHECK(r(300) == "c" && r(100000) == "c");
}

int main() {
  test_cop1_rules();
  test_cop2_rules();
  test_counting();
  test_resolver();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("census tests passed\n");
  return 0;
}
