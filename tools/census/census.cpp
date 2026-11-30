#include "census.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <ostream>

#include "fp_rules.h"

#ifdef _MSC_VER
#include <intrin.h>
#define KAMATA_NOINLINE __declspec(noinline)
#define KAMATA_RETURN_ADDRESS() _ReturnAddress()
#else
#define KAMATA_NOINLINE __attribute__((noinline))
#define KAMATA_RETURN_ADDRESS() __builtin_return_address(0)
#endif

namespace kamata::census {

namespace {
Recorder g_recorder;

const char* const kRuleNames[] = {
  "cop1.add", "cop1.sub", "cop1.mul", "cop1.div", "cop1.sqrt", "cop1.cvt_w_s",
  "cop1.c_eq", "cop1.c_lt", "cop1.c_le",
  "cop2.add", "cop2.sub", "cop2.mul", "cop2.div", "cop2.max", "cop2.min", "cop2.ftoi",
};
static_assert(sizeof(kRuleNames) / sizeof(kRuleNames[0]) == static_cast<std::size_t>(Rule::Count_));

inline bool same_bits(float a, float b) { return rule::bits(a) == rule::bits(b); }

// Each helper reads its own return address first thing, then records.
#define KAMATA_COUNT_FLOAT(NAME, RULE, PLAIN_EXPR, ARGS, CALL)             \
  KAMATA_NOINLINE float NAME ARGS {                                        \
    const void* const site = KAMATA_RETURN_ADDRESS();                      \
    const float r = rule::NAME CALL;                                       \
    const float p = (PLAIN_EXPR);                                          \
    if (!same_bits(r, p)) g_recorder.record(site, RULE);                   \
    return r;                                                              \
  }
}  // namespace

const char* rule_name(Rule r) {
  const auto i = static_cast<std::size_t>(r);
  return i < sizeof(kRuleNames) / sizeof(kRuleNames[0]) ? kRuleNames[i] : "?";
}

Recorder& recorder() { return g_recorder; }

KAMATA_COUNT_FLOAT(cop1_add, Rule::Cop1Add, a + b, (float a, float b), (a, b))
KAMATA_COUNT_FLOAT(cop1_sub, Rule::Cop1Sub, a - b, (float a, float b), (a, b))
KAMATA_COUNT_FLOAT(cop1_mul, Rule::Cop1Mul, a * b, (float a, float b), (a, b))
KAMATA_COUNT_FLOAT(cop1_div, Rule::Cop1Div, a / b, (float a, float b), (a, b))
KAMATA_COUNT_FLOAT(cop1_sqrt, Rule::Cop1Sqrt, std::sqrt(a), (float a), (a))
KAMATA_COUNT_FLOAT(cop2_add, Rule::Cop2Add, a + b, (float a, float b), (a, b))
KAMATA_COUNT_FLOAT(cop2_sub, Rule::Cop2Sub, a - b, (float a, float b), (a, b))
KAMATA_COUNT_FLOAT(cop2_mul, Rule::Cop2Mul, a * b, (float a, float b), (a, b))
KAMATA_COUNT_FLOAT(cop2_div, Rule::Cop2Div, a / b, (float a, float b), (a, b))
// The plain port of VU max and min is the lane of maxps and minps.
KAMATA_COUNT_FLOAT(cop2_max, Rule::Cop2Max, (a > b) ? a : b, (float a, float b), (a, b))
KAMATA_COUNT_FLOAT(cop2_min, Rule::Cop2Min, (a < b) ? a : b, (float a, float b), (a, b))

// Conversions: the plain port truncates; out of range it is undefined in C++,
// so an out-of-range input always counts as an event.
KAMATA_NOINLINE std::int32_t cop1_cvt_w_s(float a) {
  const void* const site = KAMATA_RETURN_ADDRESS();
  const std::int32_t r = rule::cop1_cvt_w_s(a);
  if ((rule::bits(a) & rule::kExpMask) > 0x4E800000u) g_recorder.record(site, Rule::Cop1CvtWS);
  return r;
}
KAMATA_NOINLINE std::int32_t cop2_ftoi(float src, float scale) {
  const void* const site = KAMATA_RETURN_ADDRESS();
  const std::int32_t r = rule::cop2_ftoi(src, scale);
  if ((rule::bits(src * scale) & rule::kExpMask) > 0x4E800000u) g_recorder.record(site, Rule::Cop2Ftoi);
  return r;
}

// Compares: plain operands against the flushed ones.
#define KAMATA_COUNT_CMP(NAME, RULE, OP)                                   \
  KAMATA_NOINLINE bool NAME(float a, float b) {                            \
    const void* const site = KAMATA_RETURN_ADDRESS();                      \
    const bool r = rule::NAME(a, b);                                       \
    if (r != (a OP b)) g_recorder.record(site, RULE);                      \
    return r;                                                              \
  }
KAMATA_COUNT_CMP(cop1_c_eq, Rule::Cop1CEq, ==)
KAMATA_COUNT_CMP(cop1_c_lt, Rule::Cop1CLt, <)
KAMATA_COUNT_CMP(cop1_c_le, Rule::Cop1CLe, <=)

std::vector<TableRow> build_table(const Recorder& rec, const Resolver& resolve) {
  std::map<std::pair<std::string, std::string>, TableRow> rows;
  for (const auto& [key, n] : rec.counts()) {
    const std::string fn = resolve ? resolve(key.site) : std::string("?");
    const std::string rn = rule_name(key.rule);
    auto it = rows.find({rn, fn});
    if (it == rows.end()) it = rows.emplace(std::make_pair(rn, fn), TableRow{rn, fn, 0, 0}).first;
    ++it->second.sites;
    it->second.count += n;
  }
  std::vector<TableRow> out;
  out.reserve(rows.size());
  for (auto& kv : rows) out.push_back(std::move(kv.second));
  return out;
}

void write_table(std::ostream& out, const std::vector<TableRow>& rows) {
  out << "rule\tfunction\tsites\tcount\n";
  for (const auto& r : rows) out << r.rule << '\t' << r.function << '\t' << r.sites << '\t' << r.count << '\n';
}

Resolver make_nearest_resolver(std::vector<Symbol> symbols) {
  std::sort(symbols.begin(), symbols.end(), [](const Symbol& a, const Symbol& b) { return a.address < b.address; });
  return [syms = std::move(symbols)](std::uintptr_t site) -> std::string {
    auto it = std::upper_bound(syms.begin(), syms.end(), site,
                               [](std::uintptr_t s, const Symbol& sym) { return s < sym.address; });
    return it == syms.begin() ? std::string("?") : std::prev(it)->name;
  };
}

}  // namespace kamata::census
