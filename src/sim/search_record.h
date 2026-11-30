#pragma once
// The record the segment search (0x20E8F0) works on: the original passes it by address, and the places it sits at are the start of the work record,
// +0x280 of it (read by the view of 0x208308) and +0xB50 of it (0x20C358). Where each member sits in the block is the field map in
// tests/v1/thunks/search_map.h. The point and the segment to start from are the search's inputs, the rest what it leaves.
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

struct SearchRecord {
  core::Vec4 point;              // the position looked for (State: the caller puts it there)
  std::int32_t segment;          // the segment to start from (State)
  core::Vec4 scale;              // (the scale of the edge offsets, 0, 0, 1) (Output)
  std::uint32_t nodeRef;         // the node found: a ref (the node number plus one in the state; the V1 adapters keep the guest address) (Output)
  std::uint32_t nextRef;         // and the one after it, the same (Output)
  float crossFirst, crossSecond; // the y of the two cross products of the last look (Output)
  std::int32_t found;            // the segment found (Output)
  std::int32_t next;             // the one after it (Output)
  std::int32_t steps;            // how many times the search moved (Output)
};

}  // namespace kamata::sim
