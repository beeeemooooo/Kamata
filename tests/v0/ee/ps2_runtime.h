// V0 execution layer, runtime state and guest-memory rules (tests/v0 only,
// never part of kamata).
//
// Written from the generated sources, the R5900 instruction set and
// docs/PLAN.md 6.1 only, without the Fukami runtime headers (2026-11-01).
//
// What this layer models: one block of main RAM, 32 MiB, reached through the
// three windows 0x0xxxxxxx, 0x8xxxxxxx and 0xAxxxxxxx (the address wraps
// inside the block). Any other access is not performed, returns zero or is
// dropped, and is counted in PS2Runtime::violations. Calls the layer does not
// implement (breaks, syscalls, exceptions, the function table and the
// microprogram engine) are counted in the same way.
#pragma once

#include <cstdint>
#include <immintrin.h>
#include <cstring>
#include <set>
#include <unordered_map>

// Guest register file. The four 128-bit banks come first so that every one
// of them sits on a 16-byte boundary with no padding; the integer slot of a
// GPR is the full register, its low 64 bits being the architectural value.
// The vector registers are in the order of the oracle's snapshot image (docs/formats/ORACLE_TREE.md, section 3).
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4324)  // the size is padded to the 16-byte alignment on purpose
#endif
struct R5900Context {
  float f[32] = {};
  __m128 vu0_vf[32] = {};
  __m128 vu0_acc = {};
  __m128 vu0_r = {};
  __m128i r[32] = {};
  std::uint64_t hi = 0, lo = 0, hi1 = 0, lo1 = 0;
  std::uint32_t fcr31 = 0;
  std::uint32_t branch_pc = 0;
  std::uint32_t pc = 0;
  // A word rather than a bool: 0 or 1.
  std::uint32_t in_delay_slot = 0;
  float vu0_q = 0.0f, vu0_p = 0.0f, vu0_i = 0.0f;
  std::uint16_t vi[16] = {};
  std::uint16_t vu0_status = 0;
  std::uint32_t vu0_mac_flags = 0, vu0_clip_flags = 0;
  std::uint32_t cop2_ccr[32] = {};
};
#ifdef _MSC_VER
#pragma warning(pop)
#endif

class PS2Runtime;

// Entry point of one recompiled function.
using RecompiledFunction = auto (*)(std::uint8_t* rdram_, R5900Context* cpu_, PS2Runtime* host_) -> void;

inline constexpr std::uint32_t PS2_RAM_SIZE = 32u * 1024u * 1024u;
inline constexpr std::uint32_t EXCEPTION_INTEGER_OVERFLOW = 12u;

// Every access or call the layer did not perform. The first one is kept with
// its text and address; the count is what the harness compares.
struct RuntimeViolations {
  unsigned count = 0;
  const char* first_what = nullptr;
  std::uint32_t first_address = 0;
};

class PS2Runtime {
 public:
  RuntimeViolations violations{};
  // Every computed call to an address nobody registered, kept so that one run lists them all.
  std::set<std::uint32_t> unregistered_lookups;

  void violation(const char* what, std::uint32_t address = 0) {
    if (violations.count++ == 0) {
      violations.first_what = what;
      violations.first_address = address;
    }
  }

  // Calls the layer does not implement.
  void handleBreak(std::uint8_t*, R5900Context*) { violation("break is not modelled"); }
  // The tree makes one system call, the cache flush (number 100 in v1): it writes no byte the simulation reads, so it
  // does nothing here. Any other number is a violation.
  void handleSyscall(std::uint8_t*, R5900Context* cpu, std::uint32_t) {
    constexpr std::uint32_t kFlushCache = 100u;
    if (static_cast<std::uint32_t>(_mm_cvtsi128_si32(cpu->r[3])) != kFlushCache) violation("syscall is not modelled");
  }
  void SignalException(R5900Context*, std::uint32_t) { violation("exception is not modelled"); }

  // Preemption never happens here: a V0 run is one call.
  bool shouldPreemptGuestExecution() const { return false; }

  // Direct calls go straight to the generated function. A computed call (jalr, jr to a function pointer) is looked up in
  // the table the harness registers; an address that is not in it is a violation.
  void registerFunction(std::uint32_t address, RecompiledFunction function) { table_[address] = function; }
  bool hasFunction(std::uint32_t address) const { return table_.find(address) != table_.end(); }
  RecompiledFunction lookupFunction(std::uint32_t address) {
    const auto found = table_.find(address);
    if (found == table_.end()) {
      violation("function lookup of an address that is not registered", address);
      unregistered_lookups.insert(address);
      return [](std::uint8_t*, R5900Context*, PS2Runtime*) {};  // the caller calls what it is given
    }
    return found->second;
  }

  // The scratchpad (0x70000000, 16 KiB): the harness points this at a block it owns. Without one, every access to that
  // window is a violation.
  void setScratchpad(std::uint8_t* block) { scratchpad_ = block; }

  // Instrumentation hooks of the generated code: nothing to record here.
  void gate3CheckpointV1(R5900Context*) {}
  void gate3BeginInstructionV1(R5900Context*) {}
  void gate3ChargeNamedHleV1(R5900Context*, const char*) {}

  // Typed access to main RAM. Misaligned or out-of-window accesses are
  // violations: a load returns zero and a store is dropped.
  template <class T>
  T guestLoad(std::uint8_t* ram, std::uint32_t addr) {
    T value;
    std::memset(&value, 0, sizeof value);
    if (std::uint8_t* where = locate<T>(ram, addr, false)) {
      void* dst = &value;
      std::memcpy(dst, where, sizeof value);
    }
    return value;
  }
  template <class T>
  void guestStore(std::uint8_t* ram, std::uint32_t addr, T value) {
    if (std::uint8_t* where = locate<T>(ram, addr, true)) std::memcpy(where, &value, sizeof value);
  }

  // The generated code's MMIO-labelled accesses come through these. Device and
  // scratchpad space are not modelled, so they are violations like any other
  // address outside main RAM.
  std::uint32_t Load32(std::uint8_t* ram, R5900Context*, std::uint32_t addr) {
    return guestLoad<std::uint32_t>(ram, addr);
  }
  void Store32(std::uint8_t* ram, R5900Context*, std::uint32_t addr, std::uint32_t value) {
    guestStore<std::uint32_t>(ram, addr, value);
  }

 private:
  static constexpr std::uint32_t kRamMask = PS2_RAM_SIZE - 1u;

  static constexpr std::uint32_t kScratchpadBytes = 0x4000u;

  // Where the access of type T lands, or null when it may not be performed (then it is recorded).
  template <class T>
  std::uint8_t* locate(std::uint8_t* ram, std::uint32_t addr, bool store) {
    constexpr std::uint32_t width = sizeof(T);
    const std::uint32_t top = addr / 0x10000000u;
    const bool scratch = top == 7u && scratchpad_ != nullptr && (addr & 0x0FFFFFFFu) <= kScratchpadBytes - width;
    if (top != 0u && top != 8u && top != 0xAu && !scratch) {
      violation(store ? "store outside main RAM and the scratchpad" : "load outside main RAM and the scratchpad", addr);
      return nullptr;
    }
    if ((addr & (width - 1u)) != 0u) {
      violation(store ? "misaligned store" : "misaligned load", addr);
      return nullptr;
    }
    return scratch ? scratchpad_ + (addr & 0x0FFFFFFFu) : ram + (addr & kRamMask);
  }

  std::unordered_map<std::uint32_t, RecompiledFunction> table_;
  std::uint8_t* scratchpad_ = nullptr;
};

// Generated sources include either this header or ps2_runtime_macros.h; the
// instruction helpers belong to the same layer, so both get both.
#include "ps2_runtime_macros.h"
