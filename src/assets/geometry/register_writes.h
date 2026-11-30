#pragma once
// The packets a model's data sends the graphics chip (docs/formats/COURSE_MODEL.md, 3.3): a tag of 16 bytes, then its data. A
// model uses them for one thing, writes of draw state (the texture, the blend, the tests) as pairs of a value and a register
// address. This reads those writes into a MaterialState and steps over every other kind of data.
#include <cstdint>
#include <span>

#include "assets/geometry/material_state.h"
#include "core/status.h"

namespace kamata::assets::geometry {

// The primitive word of a tag (bits 47 to 57), and whether the tag carries it (bit 46).
struct TagPrimitive {
  bool present = false;
  std::uint32_t attributes = 0;
};
TagPrimitive tagPrimitive(std::uint64_t tagLow);

// Applies every register write of the packets in `bytes`, from the first tag to the tag that ends the packet (or the end).
// Fails when a tag's data runs past `bytes`, and when a write names a register the state does not hold.
core::Status applyRegisterWrites(std::span<const std::uint8_t> bytes, MaterialState& state);

}  // namespace kamata::assets::geometry
