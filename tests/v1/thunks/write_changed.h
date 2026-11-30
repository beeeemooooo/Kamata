#pragma once
// Stores that skip a value the function left as it was: a word that is not touched keeps its bits, and a denormal that was already there
// is not counted as a value a port wrote (thunk.h, Call::writeFloat). For records a port reads whole and writes back.
#include <cstdint>
#include <cstring>

#include "core/vec4.h"
#include "thunk.h"

namespace kamata::v1 {

inline bool sameBits(const core::Vec4& a, const core::Vec4& b) { return std::memcmp(&a, &b, sizeof a) == 0; }
inline bool sameBits(const core::Mat4& a, const core::Mat4& b) { return std::memcmp(&a, &b, sizeof a) == 0; }

inline void writeVec4IfChanged(Call& call, std::uint32_t at, const core::Vec4& before, const core::Vec4& now) {
  if (!sameBits(before, now)) call.writeVec4(at, now);
}
inline void writeMat4IfChanged(Call& call, std::uint32_t at, const core::Mat4& before, const core::Mat4& now) {
  if (!sameBits(before, now)) call.writeMat4(at, now);
}
inline void writeWordIfChanged(Call& call, std::uint32_t at, std::uint32_t before, std::uint32_t now) {
  if (before != now) call.writeU32(at, now);
}
inline void writeFloatIfChanged(Call& call, std::uint32_t at, float before, float now) {
  if (std::memcmp(&before, &now, sizeof now) != 0) call.writeFloat(at, now);
}

}  // namespace kamata::v1
