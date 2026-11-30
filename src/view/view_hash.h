#pragma once
// The value-by-value hash of a ViewFacts (docs/behaviour/view.md 3): every field of every part that counts, each mixed in on its own, the
// version first. What does not count is not read: the cars past `carCount`, the blocks past `blockCount`, the lights past `count`. This is
// what the tests and V4 compare and what the renderer's own hash (V7) is fed with.
#include <cstdint>

#include "core/outcome.h"
#include "view/view_facts.h"

namespace kamata::view {

std::uint64_t hashViewFacts(const ViewFacts& facts);

// A frame: the count of its views and the hash of each view, in order (the version first). A one-view frame's hash is not its view's. Refused, saying which, for a frame over its capacity
// (`withinCapacity`) or whose views do not hold one scene (`sameScene`): the frame is a run-time input (the adapter's), and a release build must not hash a broken one.
[[nodiscard]] core::Outcome<std::uint64_t> hashFrameFacts(const FrameFacts& frame);

// Whether the views hold one scene: what a frame's views share (the cars' own facts, the particles, the sparks, the scenery, the props, the clock, the flyover's fades, the depth of field and the grade: `hashScene`'s
// list in view_hash.cpp, bound to the structs by structured bindings) is equal in every one of them. `hashFrameFacts` and `interpolate` refuse a frame that breaks it.
bool sameScene(const FrameFacts& frame);

}  // namespace kamata::view
