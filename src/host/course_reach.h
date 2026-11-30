#pragma once
// A longer reach of the course draw (ours, the view's, not the game's; playtest 5, 3; kamata.ini `draw_distance`). The game draws the blocks of ONE visibility list, the one of the viewer's section and the camera's octant
// (docs/behaviour/draw-select.md 2), and whatever lies outside that baked list appears when the camera enters the next section. This adds the blocks of the same octant's lists of the sections
// before and after the viewer's, to the end of the list (the farthest end: the course draw walks the list backwards, so they are drawn first), each block once. A pure function over the draw
// data and the selection's own slot; it writes nothing the simulation holds, and the selection the game's rules made is left as it is (the lockstep against the oracle still compares that).
#include <algorithm>
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>

#include "host/view_choices.h"
#include "sim/draw_data.h"
#include "sim/draw_select.h"
#include "sim/draw_select_course.h"

namespace kamata::host {

inline constexpr std::uint32_t kMaxReachedBlocks = 1024;   // the view contract's room (`view::kMaxDrawnBlocks`; the adapter asserts it)

struct ReachedBlocks {
  std::uint32_t count = 0;
  std::uint32_t nearCount = 0;   // the game's: the extra blocks are all after it
  std::array<std::uint16_t, kMaxReachedBlocks> blocks{};
};

// The blocks the selection chose, then those of the lists of the `sections` sections on each side of its section (nearest sections first, the ring wrapping round), each block once, up to
// `kMaxReachedBlocks`. The selection holds the list it took (`listSection`, `listOctant`) and the view's layout word (`listDetail`, which picks the counts a list takes). With `sections` 0 it is the
// selection's own blocks; so it is for a selection with no camera pose (no list was taken).
// `sections` is at most `kMaxDrawDistance` (the settings and the command line refuse more).
inline ReachedBlocks reachedBlocks(const sim::DrawData& data, const sim::DrawSelection& selection, unsigned sections) {
  const sim::VisibleBlocks& chosen = selection.blocks;
  ReachedBlocks out;
  out.count = chosen.count;
  out.nearCount = chosen.nearCount;
  for (std::uint32_t i = 0; i < chosen.count; ++i) out.blocks[i] = chosen.blocks[i];
  const auto ring = static_cast<std::int64_t>(data.sections());
  if (sections == 0 || ring == 0 || !selection.posed || selection.listOctant < 0 || selection.listOctant >= static_cast<std::int32_t>(sim::kVisibilityOctants)) return out;
  std::bitset<0x10000> seen;
  for (std::uint32_t i = 0; i < out.count; ++i) seen[out.blocks[i]] = true;
  for (unsigned step = 1; step <= sections; ++step) {
    for (const std::int64_t side : {std::int64_t{1}, std::int64_t{-1}}) {
      const std::int64_t section = ((selection.listSection + side * static_cast<std::int64_t>(step)) % ring + ring) % ring;
      const std::size_t index = static_cast<std::size_t>(section) * sim::kVisibilityOctants + static_cast<std::size_t>(selection.listOctant);
      const sim::VisibleBlocks list = sim::copyVisibleBlocks(data.visibility[index], selection.listDetail);
      for (std::uint32_t i = 0; i < list.count && out.count < kMaxReachedBlocks; ++i) {
        if (seen[list.blocks[i]]) continue;
        seen[list.blocks[i]] = true;
        out.blocks[out.count++] = list.blocks[i];
      }
    }
  }
  return out;
}

}  // namespace kamata::host
