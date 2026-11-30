#pragma once
// V0 harness core (plan 7.2 and 7.3): one ported function against the
// generated code it ports, on the same inputs, fuzzed too. Bring-up only:
// nothing here ships and nothing here is in src/.
//
// This header does not know Fukami. A Case holds two callbacks, one that runs
// the reference (generated code, or a stand-in) and one that runs the port,
// each on its own guest memory with the same input. Outputs are compared
// bitwise; the memory regions the function may write are compared byte for
// byte.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace kamata::v0 {

// ---- Random numbers ---------------------------------------------------------
// Own generator (xorshift64*), so a seed reproduces the same inputs on any
// compiler and library.
class Rng {
 public:
  explicit Rng(std::uint64_t seed) : s_(seed ? seed : 0x9E3779B97F4A7C15ull) {}
  std::uint64_t u64() {
    s_ ^= s_ >> 12; s_ ^= s_ << 25; s_ ^= s_ >> 27;
    return s_ * 0x2545F4914F6CDD1Dull;
  }
  std::uint32_t u32() { return static_cast<std::uint32_t>(u64() >> 32); }
  // Uniform in [0, n); modulo bias is irrelevant for fuzzing.
  std::uint32_t below(std::uint32_t n) { return n ? u32() % n : 0; }
  bool coin() { return (u64() >> 63) != 0; }
 private:
  std::uint64_t s_;
};

// ---- Float inputs -----------------------------------------------------------
enum class Domain {
  Moderate,  // finite normals in a range where no sum or product over- or underflows: the port must match exactly
  Wide,      // any finite normal, either sign, any exponent: rules may fire on overflow and underflow
  Full,      // any bit pattern, biased toward denormals, Inf, NaN, +-0, +-Fmax
};

inline float f32_from_bits(std::uint32_t u) { float f; std::memcpy(&f, &u, sizeof f); return f; }
inline std::uint32_t f32_bits(float f) { std::uint32_t u; std::memcpy(&u, &f, sizeof u); return u; }

inline std::uint32_t gen_float_bits(Rng& r, Domain d) {
  const std::uint32_t sign = r.coin() ? 0x80000000u : 0u;
  const std::uint32_t mant = r.u32() & 0x007FFFFFu;
  switch (d) {
    case Domain::Moderate: {
      const std::uint32_t exp = 127u - 40u + r.below(81u);  // 2^-40 .. 2^40
      return sign | (exp << 23) | mant;
    }
    case Domain::Wide: {
      const std::uint32_t exp = 1u + r.below(254u);  // 1..254
      return sign | (exp << 23) | mant;
    }
    case Domain::Full:
    default:
      break;
  }
  switch (r.below(10)) {
    case 0: return sign;                                  // +-0
    case 1: return sign | mant;                           // denormal (or 0)
    case 2: return sign | 0x7F800000u;                    // +-Inf
    case 3: return sign | 0x7F800000u | (mant | 1u);      // NaN
    case 4: return sign | 0x7F7FFFFFu;                    // +-Fmax
    case 5: return sign | 0x00800000u | mant;             // smallest normal binade
    case 6: return sign | 0x3F800000u | mant;             // [1, 2)
    default: return r.u32();                              // anything
  }
}
inline float gen_float(Rng& r, Domain d) { return f32_from_bits(gen_float_bits(r, d)); }

// ---- Guest memory -----------------------------------------------------------
// A flat block addressed like main RAM (mask 0x01FFFFFF, as the generated code
// masks it). The harness owns two of these per case so the reference and the
// port cannot see each other's writes. Zero-filled lazily by the OS.
class GuestMem {
 public:
  static constexpr std::uint32_t kSize = 32u * 1024u * 1024u;
  static constexpr std::uint32_t kMask = kSize - 1u;

  GuestMem() : ram_(static_cast<std::uint8_t*>(std::calloc(kSize, 1))) {
    if (!ram_) { std::fprintf(stderr, "v0: cannot allocate guest memory\n"); std::abort(); }
  }
  ~GuestMem() { std::free(ram_); }
  GuestMem(const GuestMem&) = delete;
  GuestMem& operator=(const GuestMem&) = delete;

  std::uint8_t* base() { return ram_; }
  const std::uint8_t* base() const { return ram_; }

  std::uint32_t read32(std::uint32_t addr) const { std::uint32_t v; std::memcpy(&v, ram_ + (addr & kMask), 4); return v; }
  void write32(std::uint32_t addr, std::uint32_t v) { std::memcpy(ram_ + (addr & kMask), &v, 4); }
  float readf(std::uint32_t addr) const { return f32_from_bits(read32(addr)); }
  void writef(std::uint32_t addr, float f) { write32(addr, f32_bits(f)); }

  void fill_noise(std::uint32_t addr, std::uint32_t bytes, Rng& r) {
    for (std::uint32_t i = 0; i < bytes; ++i) ram_[(addr + i) & kMask] = static_cast<std::uint8_t>(r.u32() >> 24);
  }
  bool region_equal(const GuestMem& o, std::uint32_t addr, std::uint32_t bytes) const {
    return std::memcmp(ram_ + (addr & kMask), o.ram_ + (addr & kMask), bytes) == 0;
  }

 private:
  std::uint8_t* ram_;
};

// ---- Cases ------------------------------------------------------------------
struct Region { std::uint32_t addr; std::uint32_t bytes; };

// In: the input record. Out: what the function returns (registers it is
// documented to set; temporaries it clobbers are not part of the contract).
template <class In, class Out>
struct Case {
  std::string name;
  std::vector<Region> regions;                                   // memory compared after both ran
  std::function<In(Rng&, Domain)> make_input;
  std::function<Out(GuestMem&, const In&)> reference;            // runs the generated code
  std::function<Out(GuestMem&, const In&)> port;                 // runs the port
  std::function<bool(const Out&, const Out&)> out_equal;         // bitwise
  std::function<std::string(const In&)> describe_in;
  std::function<std::string(const Out&)> describe_out;
  // Setup that must be identical on both memories before each run (noise,
  // pokes). Called once per memory with a fresh generator seeded from `seed`.
  std::function<void(GuestMem&, const In&, std::uint64_t seed)> prepare;
  // Violations counted by the reference side since the last call (accesses
  // outside plain RAM); the harness fails the iteration when it is not zero.
  std::function<unsigned()> take_violations;
};

struct Report {
  std::string name;
  Domain domain = Domain::Moderate;
  std::uint64_t seed = 0;
  std::uint64_t iterations = 0;
  std::uint64_t out_mismatches = 0;
  std::uint64_t memory_mismatches = 0;
  std::uint64_t violations = 0;
  std::string first_failure;           // printable, with the input
  std::uint64_t first_failure_iteration = 0;
  bool ok() const { return out_mismatches == 0 && memory_mismatches == 0 && violations == 0; }
};

// Per-iteration hook (optional): sees every input with the two outputs, e.g.
// to tally which mismatches a census event explains.
template <class In, class Out>
using Observer = std::function<void(const In&, const Out& ref, const Out& port, bool equal)>;

template <class In, class Out>
Report run(Case<In, Out>& c, std::uint64_t iterations, std::uint64_t seed, Domain domain,
           GuestMem& mem_ref, GuestMem& mem_port, std::type_identity_t<Observer<In, Out>> observe = nullptr) {
  Report rep;
  rep.name = c.name; rep.domain = domain; rep.seed = seed;
  Rng rng(seed);
  for (std::uint64_t i = 0; i < iterations; ++i) {
    const In in = c.make_input(rng, domain);
    const std::uint64_t prep_seed = rng.u64();
    c.prepare(mem_ref, in, prep_seed);
    c.prepare(mem_port, in, prep_seed);
    if (c.take_violations) (void)c.take_violations();
    const Out ref = c.reference(mem_ref, in);
    const unsigned viol = c.take_violations ? c.take_violations() : 0u;
    const Out got = c.port(mem_port, in);
    const bool equal = c.out_equal(ref, got);
    bool mem_ok = true;
    for (const Region& rg : c.regions) mem_ok = mem_ok && mem_ref.region_equal(mem_port, rg.addr, rg.bytes);
    ++rep.iterations;
    if (!equal) ++rep.out_mismatches;
    if (!mem_ok) ++rep.memory_mismatches;
    if (viol) ++rep.violations;
    if (observe) observe(in, ref, got, equal);
    if ((!equal || !mem_ok || viol) && rep.first_failure.empty()) {
      rep.first_failure_iteration = i;
      rep.first_failure = "iteration " + std::to_string(i) + " seed " + std::to_string(seed) + ": input " +
          c.describe_in(in) + "; reference " + c.describe_out(ref) + "; port " + c.describe_out(got) +
          (mem_ok ? "" : "; memory differs") + (viol ? "; reference left plain RAM" : "");
    }
  }
  return rep;
}

inline const char* domain_name(Domain d) {
  return d == Domain::Moderate ? "moderate" : d == Domain::Wide ? "wide" : "full";
}

inline void print(const Report& r) {
  std::printf("v0 %-28s %-8s seed %llu: %llu iterations, %llu output, %llu memory mismatches, %llu violations\n",
              r.name.c_str(), domain_name(r.domain), static_cast<unsigned long long>(r.seed),
              static_cast<unsigned long long>(r.iterations), static_cast<unsigned long long>(r.out_mismatches),
              static_cast<unsigned long long>(r.memory_mismatches), static_cast<unsigned long long>(r.violations));
  if (!r.first_failure.empty()) std::printf("   first: %s\n", r.first_failure.c_str());
}

}  // namespace kamata::v0
