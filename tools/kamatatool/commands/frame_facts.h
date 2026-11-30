#pragma once
// A `ViewFacts` made by hand for the frame commands (K3 R3): the camera hung over the first block of a course's first visibility list, the blocks of that
// list, and a few cars ahead. It stands in for the adapter (S1, S4) until the race can run from the disc; it lives in the tools and is never part of
// `buildFrame`.
#include <cstddef>

#include "commands/frame_source.h"
#include "core/vec4.h"
#include "view/view_facts.h"

namespace kamata::tool {

struct FrameFactsOptions {
  std::size_t section = 0;       // which visibility list: section and octant
  std::size_t octant = 0;
  std::size_t maxBlocks = 200;   // of the list's blocks, the first so many
  float yaw = 0.0f;              // the camera's heading about the vertical axis, radians
  core::Vec4 eyeOffset = {0.0f, -40.0f, -120.0f, 0.0f};  // from the middle of the first block, in the camera's own frame before the yaw
  float step = 0.0f;             // moves the camera and the cars along z by `step` world units (a later tick)
};

view::ViewFacts makeFrameFacts(const FrameSource& source, const FrameFactsOptions& options);

}  // namespace kamata::tool
