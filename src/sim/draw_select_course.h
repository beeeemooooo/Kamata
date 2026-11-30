#pragma once
// The course blocks a view draws (docs/behaviour/draw-select.md 2; ledger `docs/ledger/select-ledger.tsv`): the viewed car's node and the camera's heading pick a visibility
// list (0x21D850 with 0x21AE80), and the view's detail word picks the counts it takes of it (0x21AF20, copied by 0x21D0B0). Pure functions over the words the original reads;
// nothing here knows an address. `draw_select_step.h` binds them to the simulation's records; the V0 and the lockstep feed them from the original's memory.
#include <cstddef>
#include <cstdint>

#include "sim/draw_data.h"
#include "sim/draw_select.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// 0x21D850, 0x21D930, 0x21DA10 and 0x21DAF0 (the views' course draws; one writer of the word, 0x21AFF0) take the viewed car's node into the ring: the node plus the shift word (`DrawData::nodeShift`, the word 0x334DA8 that the course file's visibility header sets: 0 in the owner's course, -311 in the demo's) plus the node count in 32 bits, modulo the node count (signed).
inline std::int32_t wrappedNode(std::int32_t node, std::int32_t nodeShift, std::int32_t nodeCount) {
  if (nodeCount == 0) throw SimFault("draw select 0x21D850: a course with no nodes");
  const std::uint32_t sum = static_cast<std::uint32_t>(node) + static_cast<std::uint32_t>(nodeShift) + static_cast<std::uint32_t>(nodeCount);
  return static_cast<std::int32_t>(sum) % nodeCount;
}

// 0x21AE80: the section of the course a node is in (a run of 20 nodes) and the octant of the camera's heading: the heading is brought into 0 to 2 pi by adding a turn to a
// negative one, divided by an eighth of a turn, rounded to the nearest (the original adds 0.5 in double and truncates toward zero), and taken modulo 8. A heading at or above
// 2 pi turns more than once round and gives the octant it lands in; one below -2 pi less one and a half eighths (about -7.46) gives a negative octant, which the lookup refuses, and a heading
// that is not finite is refused here.
struct ListSlot {
  std::int32_t section = 0;
  std::int32_t octant = 0;
};

inline constexpr std::int32_t kNodesPerSection = 0x14;

inline ListSlot sectionAndOctant(const DrawConstants& constants, std::int32_t wrapped, float heading) {
  ListSlot slot;
  slot.section = wrapped / kNodesPerSection;
  if (heading < 0.0f) heading = heading + constants.fullTurn;
  const double eighths = static_cast<double>(heading / constants.octantTurn) + 0.5;
  if (!(eighths > -1.0e9 && eighths < 1.0e9)) throw SimFault("draw select 0x21AE80: the camera's heading is not a finite angle");
  const std::int32_t whole = static_cast<std::int32_t>(static_cast<std::int64_t>(eighths));
  const std::int32_t adjusted = whole < 0 ? whole + 7 : whole;
  slot.octant = whole - (adjusted >> 3) * 8;   // the remainder by 8 as the original computes it: a shift of the (negative) sum by arithmetic right shift
  return slot;
}

inline ListSlot listSlotOf(const DrawConstants& constants, std::int32_t node, std::int32_t nodeShift, std::int32_t nodeCount, float heading) {
  return sectionAndOctant(constants, wrappedNode(node, nodeShift, nodeCount), heading);
}

// The blocks a view draws from one list, nearest first (0x21AF20, then 0x21D0B0's copy): the count and the number of near ones depend on the view's detail word (0x334DD8, 0
// in a single-player race): detail 1 takes the header's byte `a` and `d`; 2 and 3 take `b` and `c`; any other value the whole list and `c`. Each is clamped to 256.
inline VisibleBlocks copyVisibleBlocks(const VisibilityList& list, std::int32_t detail) {
  std::uint32_t count, nearCount;
  if (detail == 1) {
    count = list.countView1;
    nearCount = list.nearView1;
  } else {
    count = (detail == 2 || detail == 3) ? list.countView23 : list.count;
    nearCount = list.nearOther;
  }
  if (count > kMaxVisibleBlocks) count = kMaxVisibleBlocks;
  if (nearCount > kMaxVisibleBlocks) nearCount = kMaxVisibleBlocks;
  if (count > list.blocks.size()) throw SimFault("draw select 0x21D0B0: the list holds fewer blocks than its count");
  VisibleBlocks out;
  out.count = count;
  out.nearCount = nearCount;
  for (std::uint32_t i = 0; i < count; ++i) out.blocks[i] = list.blocks[i];
  return out;
}

// The blocks of the list `slot` names (the slot `listSlotOf` made); refuses a slot the course has no list for.
inline VisibleBlocks selectBlocks(const DrawData& data, const ListSlot& slot, std::int32_t detail) {
  if (data.empty()) throw SimFault("draw select: the course has no visibility lists (load::loadDrawData has not been called)");
  const std::size_t index = static_cast<std::size_t>(slot.section) * kVisibilityOctants + static_cast<std::size_t>(slot.octant);
  if (slot.octant < 0 || slot.octant >= static_cast<std::int32_t>(kVisibilityOctants) || slot.section < 0 || index >= data.visibility.size())
    throw SimFault("draw select 0x21AF20: the course has no visibility list for this node and heading");
  return copyVisibleBlocks(data.visibility[index], detail);
}

inline VisibleBlocks selectBlocks(const DrawData& data, std::int32_t viewerNode, std::int32_t nodeCount, float heading, std::int32_t detail) {
  if (data.empty()) throw SimFault("draw select: the course has no visibility lists (load::loadDrawData has not been called)");
  return selectBlocks(data, listSlotOf(data.constants, viewerNode, data.nodeShift, nodeCount, heading), detail);
}

}  // namespace kamata::sim
