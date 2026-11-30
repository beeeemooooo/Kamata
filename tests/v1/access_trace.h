#pragma once
// A census of the memory the thunks touch (test-only; `v1_tree_lockstep --trace-accesses`). Every access a thunk makes to guest memory
// through `Call` is counted by {thunk entry, address, kind, read or write}; the table is written out when the run ends. It says which fields of which
// records the ported code reads and writes, and with what type: the input of the field maps (docs/behaviour/simstate.md 7.9, the gate check
// that every byte the tree touches is in a map).
#include <cstdint>
#include <unordered_map>

namespace kamata::v1 {

enum class AccessKind : std::uint8_t { U8, S8, U16, U32, Float, Vec4, Mat4, Quad };

inline std::unordered_map<std::uint64_t, std::uint64_t>* g_accessTrace = nullptr;  // null: not tracing

// `entry` is the address the thunk that made the access was entered at (a 22-bit value in the game's code range).
inline void traceAccess(std::uint32_t entry, std::uint32_t address, AccessKind kind, bool write) {
  if (g_accessTrace)
    ++(*g_accessTrace)[static_cast<std::uint64_t>(address) | (static_cast<std::uint64_t>(kind) << 32) | (static_cast<std::uint64_t>(write) << 40) |
                       (static_cast<std::uint64_t>(entry & 0x3FFFFFu) << 41)];
}

}  // namespace kamata::v1
