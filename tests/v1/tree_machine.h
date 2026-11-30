#pragma once
// The guest machine the update tree runs in during V1: RAM, scratchpad and registers set from an oracle entry snapshot
// (docs/formats/ORACLE_TREE.md), the tree's functions registered for computed calls, and one call of the root. This is
// the V0 execution layer (tests/v0/ee) used at tree scale; it models no machine beyond what the tree touches and counts
// everything else as a violation.
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <set>
#include <span>

#include "ps2_runtime.h"

namespace kamata::v1 {

class Call;

inline constexpr std::uint32_t kRamBytes = 0x2000000u;
inline constexpr std::uint32_t kScratchBytes = 0x4000u;

class TreeMachine {
 public:
  TreeMachine();
  ~TreeMachine();
  TreeMachine(const TreeMachine&) = delete;
  TreeMachine& operator=(const TreeMachine&) = delete;

  // Sets RAM, scratchpad and registers to an entry snapshot. `registers` is the image of ORACLE_TREE.md section 3.
  // Returns false (with a reason) when the image has the wrong size.
  bool loadEntry(std::span<const std::uint8_t> ram, std::span<const std::uint8_t> scratchpad,
                 std::span<const std::uint8_t> registers, const char** why);

  // The stack pointer the call was entered with: everything below it is dead stack when the call returns (the frames of the
  // functions it called), so a port that keeps no frame is not different from the original there.
  std::uint32_t entryStackPointer() const { return entry_stack_pointer_; }

  // One call of func_2045E8, resumed until it returns to its caller. Returns the violations it counted.
  unsigned runTree();

  // One function of the tree called on the machine as it stands, with a0 onward set from `arguments` (the other registers as the last call left them),
  // run until it returns (the hybrid lockstep, simstate.md 8.6: a callee of the root that has no stage yet). Returns the violations so far.
  unsigned callFunction(std::uint32_t address, std::initializer_list<std::uint32_t> arguments);

  // A `Call` over the machine as it stands (the global pointer and the memory of the snapshot), for the loaders that read the game's tables.
  void withCall(const std::function<void(Call&)>& use);

  // A function of the registry the machine calls through (a recorder in place of a callee, or a generated function that is not in the tree).
  void registerFunction(std::uint32_t address, RecompiledFunction function);

  // RAM and scratchpad for a loader that stores a state into them and reads it back (sim_image.h).
  std::span<std::uint8_t> mutableRam() { return {ram_.get(), kRamBytes}; }
  std::span<std::uint8_t> mutableScratchpad() { return {scratch_.get(), kScratchBytes}; }

  std::span<const std::uint8_t> ram() const { return {ram_.get(), kRamBytes}; }
  std::span<const std::uint8_t> scratchpad() const { return {scratch_.get(), kScratchBytes}; }
  // What the last `callFunction` returned: v0 and f0.
  std::int32_t resultWord() const;
  float floatResult() const;
  // Where the program counter is after the call: the caller's return address if the tree ran to its end.
  std::uint32_t returnPc() const { return context_.pc; }
  const RuntimeViolations& violations() const { return runtime_.violations; }
  const std::set<std::uint32_t>& unregisteredLookups() const { return runtime_.unregistered_lookups; }

 private:
  std::unique_ptr<std::uint8_t[]> ram_, scratch_;
  PS2Runtime runtime_;
  R5900Context context_;
  std::uint32_t entry_stack_pointer_ = 0;
};

// Defined in the registry the build generates from the port ledger: registers every function of the tree.
void registerTree(PS2Runtime& runtime);

}  // namespace kamata::v1
