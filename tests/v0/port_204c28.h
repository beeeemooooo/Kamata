#pragma once
// A hand-written port of sub_00204C28 (0x204c28-0x204c68), a leaf of the
// func_2045E8 update tree, written to prove the V0 harness. It is not a
// product port: nothing from tests/ ships, and K1 ports from Ghidra's
// decompilation into src/sim.
//
// From the disassembly (docs/research/game-index/all.txt):
//   a0, a1 = pointers to two records; a2 = flag (64-bit compare with zero)
//   a2 != 0 :  f0 = ( a1[0x58] - a0[0x78] ) + 0.5
//   a2 == 0 :  f0 = ( -a1[0x78] + a0[0x58] ) + 0.5
// The branch is a branch-likely: the delay-slot load of a1[0x58] runs only
// when it is taken. Memory is only read.
//
// The arithmetic is a template parameter, so one body serves the plain-float
// port, the rule-exact port and the counting port of the census.
#include <cstdint>

#include "v0.h"
#include "census/census.h"
#include "census/fp_rules.h"

namespace kamata::v0 {

struct PlainOps {
  static float add(float a, float b) { return a + b; }
  static float sub(float a, float b) { return a - b; }
};
struct RuleOps {
  static float add(float a, float b) { return census::rule::cop1_add(a, b); }
  static float sub(float a, float b) { return census::rule::cop1_sub(a, b); }
};
struct CountingOps {
  static float add(float a, float b) { return census::cop1_add(a, b); }
  static float sub(float a, float b) { return census::cop1_sub(a, b); }
};

template <class Ops>
inline float port_204c28(const GuestMem& m, std::uint32_t a0, std::uint32_t a1, std::uint64_t a2) {
  float f3;
  if (a2 != 0) {
    f3 = m.readf(a1 + 0x58u);
    const float f0 = m.readf(a0 + 0x78u);
    f3 = Ops::sub(f3, f0);
  } else {
    const float f0 = m.readf(a1 + 0x78u);
    const float f2 = m.readf(a0 + 0x58u);
    f3 = -f0;
    f3 = Ops::add(f3, f2);
  }
  return Ops::add(f3, 0.5f);
}

// Out of line so the census sees the sites inside one named function.
float port_204c28_counting(const GuestMem& m, std::uint32_t a0, std::uint32_t a1, std::uint64_t a2);

}  // namespace kamata::v0
