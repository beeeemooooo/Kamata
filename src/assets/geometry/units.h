#pragma once
// The units of the model data (docs/formats/COURSE_MODEL.md, 3; CAR_MODEL.md, 2); the lifters read little-endian numbers with `core::readLe32` and `core::readLe64` (core/byte_io.h). Every conversion is exact in a float, so a lifted value is the same on every host.
#include <cstddef>
#include <cstdint>
#include <span>

namespace kamata::assets::geometry {

inline constexpr float kPositionUnit = 1.0f / 16.0f;  // a position is a 16-bit integer over 16
inline constexpr float kNormalUnit = 1.0f / 4096.0f;
inline constexpr float kUvUnit = 1.0f / 4096.0f;      // a texture coordinate over the texture
inline constexpr float kColourUnit = 1.0f / 128.0f;   // a colour byte: 0x80 is 1.0

}  // namespace kamata::assets::geometry
