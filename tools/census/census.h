#pragma once
// Float census (plan sections 6.1 and 8, K0): counting variants of the rule
// helpers in fp_rules.h.
//
// A counting helper computes the rule result and the plain-float result. When
// their bits differ it records one event, keyed by the helper's caller (the
// return address) and the rule, then returns the rule result. Run over a
// recording, the events answer: at which call sites, under which rule, does
// plain float differ from the game? The answer is the list of sites that need
// a helper in Kamata.
//
// The helpers are noinline and read the return address, so the site is the
// instruction after the call. A caller that tail-calls a helper would hand
// back its own caller; generated code never does (it uses the result).
//
// Single-threaded: the recorder is a process-wide object without locking.
// Bring-up tooling: nothing here ships and nothing here is in src/.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace kamata::census {

enum class Rule : std::uint8_t {
  Cop1Add, Cop1Sub, Cop1Mul, Cop1Div, Cop1Sqrt, Cop1CvtWS,
  Cop1CEq, Cop1CLt, Cop1CLe,
  Cop2Add, Cop2Sub, Cop2Mul, Cop2Div, Cop2Max, Cop2Min, Cop2Ftoi,
  Count_
};

const char* rule_name(Rule r);  // "cop1.add", "cop2.ftoi", ...

struct SiteKey {
  std::uintptr_t site;  // return address into the caller
  Rule rule;
  friend bool operator<(const SiteKey& a, const SiteKey& b) {
    return a.site != b.site ? a.site < b.site : a.rule < b.rule;
  }
};

class Recorder {
 public:
  void record(const void* site, Rule rule) { ++counts_[SiteKey{reinterpret_cast<std::uintptr_t>(site), rule}]; ++total_; }
  void clear() { counts_.clear(); total_ = 0; }
  std::uint64_t total() const { return total_; }
  const std::map<SiteKey, std::uint64_t>& counts() const { return counts_; }

 private:
  std::map<SiteKey, std::uint64_t> counts_;
  std::uint64_t total_ = 0;
};

Recorder& recorder();  // the process-wide recorder the helpers write to

// Counting helpers: same signatures as fp_rules.h, plus the record.
float cop1_add(float a, float b);
float cop1_sub(float a, float b);
float cop1_mul(float a, float b);
float cop1_div(float a, float b);
float cop1_sqrt(float a);
std::int32_t cop1_cvt_w_s(float a);
bool cop1_c_eq(float a, float b);
bool cop1_c_lt(float a, float b);
bool cop1_c_le(float a, float b);
float cop2_add(float a, float b);
float cop2_sub(float a, float b);
float cop2_mul(float a, float b);
float cop2_div(float a, float b);
float cop2_max(float a, float b);
float cop2_min(float a, float b);
std::int32_t cop2_ftoi(float src, float scale);

// ---- Table -----------------------------------------------------------------

// Maps a site (return address) to a function name. The oracle supplies one
// built from its symbol map; tests supply a fake.
using Resolver = std::function<std::string(std::uintptr_t site)>;

struct TableRow {
  std::string rule;
  std::string function;
  std::uint64_t sites;  // distinct return addresses folded into the row
  std::uint64_t count;
};

// One row per (rule, function), sorted by rule name then function name.
std::vector<TableRow> build_table(const Recorder& rec, const Resolver& resolve);

// Tab-separated, with a header line: rule, function, sites, count.
void write_table(std::ostream& out, const std::vector<TableRow>& rows);

// A resolver over a symbol list: the symbol with the greatest address not
// above the site, or "?" when the site is below every symbol.
struct Symbol {
  std::uintptr_t address;
  std::string name;
};
Resolver make_nearest_resolver(std::vector<Symbol> symbols);

}  // namespace kamata::census
