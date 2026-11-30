#pragma once
// The state a model's stream builds up before a draw, and its conversion into a Material (material.h). A stream writes registers
// one by one (an address and a 64-bit value, as the packets carry them) and a draw reads the state; the registers are decoded at
// the draw and kept nowhere else. A write to a register this state does not hold, or a value no row of the converters names, is
// refused by name, never guessed.
#include <cstdint>
#include <string>

#include "assets/geometry/material.h"
#include "core/outcome.h"
#include "core/status.h"

namespace kamata::assets::geometry {

// The primitive types of the attributes word (its bits 0 to 2) the lifters name.
inline constexpr std::uint32_t kTriangleStrip = 4;
inline constexpr std::uint32_t kSprite = 6;

// The primitive of a draw from the attributes word of its packet tag (its bits 0 to 10: the type, the flags).
struct PrimitiveWord {
  std::uint32_t type = 0;
  Primitive primitive;
};
PrimitiveWord decodePrimitive(std::uint32_t attributes);

class MaterialState {
 public:
  // Takes a register write. Fails for a register this state does not hold.
  core::Status write(std::uint8_t registerAddress, std::uint64_t value);

  // The material of a draw with `attributes` under the state as it is. Fails, naming the register and the value, for a value no
  // row of the converters names, and for a textured draw before any texture was written.
  core::Outcome<Material> material(std::uint32_t attributes) const;

 private:
  std::uint64_t texture_ = 0, sampling_ = 0, wrap_ = 0, alpha_ = 0, test_ = 0;
  bool haveTexture_ = false;  // a texture register was written, so a textured draw has something to sample
};

}  // namespace kamata::assets::geometry
