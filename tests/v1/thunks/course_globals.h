#pragma once
// Words of the game's data that the functions of conversion group C read (the node count and flag words, the speed a detour needs, the
// game's state word, the lateral push's constants), named once (docs/behaviour/simstate.md 7.6). A second header beside globals_fields.h,
// because the groups touch no shared file; the two merge when the groups are done.
#include <cstdint>

#include "globals_fields.h"
#include "segment_record.h"
#include "sim/approach_stage.h"
#include "sim/cell_stage.h"
#include "sim/lateral_push.h"
#include "sim/segment_locate.h"
#include "sim/node_stage.h"
#include "sim/road_under_stage.h"
#include "sim/segment_stage.h"
#include "sim/track_stage.h"
#include "thunk.h"

namespace kamata::v1::globals {

inline constexpr std::uint32_t kNodeCountFromGp = 0x592C;
inline constexpr std::uint32_t kNodeFlagsFromGp = 0x5614;  // the pointer to the table of flag words, one a node
inline constexpr std::uint32_t kDetourSpeedFloorFromGp = 0x7D18;
inline constexpr std::uint32_t kKeyRingFromGp = 0x5934;    // the ring (in nodes) the key laps in
inline constexpr std::uint32_t kSearchScaleFromGp = 0x7B00;      // the scale of the edge offsets of the segment search
inline constexpr std::uint32_t kSearchThresholdFromGp = 0x7AFC;  // and the threshold of its cross products
inline constexpr std::uint32_t kLaneScaleFromGp = 0x7B08;      // the scale of the lane points' offsets of the road lookup
inline constexpr std::uint32_t kLaneThresholdFromGp = 0x7B04;  // and its threshold
inline constexpr std::uint32_t kKeyRateScaleFromGp = 0x7B38;   // the scale of the key's rate
inline constexpr std::uint32_t kWeightScaleFromGp = 0x7CF0;    // the scale of the weights of the cars listed beside a car (0x204F90)
inline constexpr std::uint32_t kSpeedScaleFromGp = 0x7CEC;     // and of the car's speed
inline constexpr std::uint32_t kApproachLead = 0x333B08;       // static data: the lead before any car sets it
inline constexpr std::uint32_t kApproachSoonest = 0x333B0C;    // and the time the two soonest start from
inline constexpr std::uint32_t kCellScaleFromGp = 0x7B54;      // the scale of the outer points' offsets of the cell search
inline constexpr std::uint32_t kCellThresholdFromGp = 0x7B50;  // its threshold
inline constexpr std::uint32_t kCellLaneScaleFromGp = 0x7B4C;  // and the scale of the lane points' offsets in the cell
inline constexpr std::uint32_t kLocateScaleFromGp = 0x7B48;    // the scale of the edge halfwords of the locate walk
inline constexpr std::uint32_t kLocateThresholdFromGp = 0x7B44;  // and its threshold
inline constexpr std::uint32_t kLocateCeiling = 0x333B14;      // static data: the largest float, which the nearest sample must beat
inline constexpr std::uint32_t kGameState = 0x1DBFCFC;     // an absolute address

inline std::int32_t nodeCount(Call& call) { return call.readS32(call.globalPointer() - kNodeCountFromGp); }
inline std::uint32_t nodeFlagWord(Call& call, std::int32_t node) {
  return call.readU32(call.readU32(call.globalPointer() - kNodeFlagsFromGp) + (static_cast<std::uint32_t>(node) << 2));
}
inline sim::DetourConstants detourConstants(Call& call) { return {call.readFloat(call.globalPointer() - kDetourSpeedFloorFromGp)}; }

// The course's values the segment search and the change of segment read (segment_stage.h).
inline sim::SearchConstants searchConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kSearchScaleFromGp), call.readFloat(gp - kSearchThresholdFromGp)};
}
inline sim::RoadConstants roadConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kLaneScaleFromGp), call.readFloat(gp - kLaneThresholdFromGp)};
}
inline sim::TrackConstants trackConstants(Call& call) { return {call.readFloat(call.globalPointer() - kKeyRateScaleFromGp)}; }
inline sim::ApproachConstants approachConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(kApproachLead), call.readFloat(kApproachSoonest), call.readFloat(gp - kWeightScaleFromGp), call.readFloat(gp - kSpeedScaleFromGp)};
}
inline sim::CellConstants cellConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kCellScaleFromGp), call.readFloat(gp - kCellThresholdFromGp), call.readFloat(gp - kCellLaneScaleFromGp)};
}
inline sim::LocateWorld locateWorld(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {nodeCount(call), call.readFloat(kLocateCeiling), {call.readFloat(gp - kLocateScaleFromGp), call.readFloat(gp - kLocateThresholdFromGp)}};
}
// False, with a trap, when the course has no nodes (the original breaks on zero before it stores anything; a negative count is not a course either:
// the locate kernels need a positive one).
inline bool hasNodes(Call& call, std::int32_t count) {
  if (count > 0) return true;
  call.trap("break 7: the course has no nodes");
  return false;
}
inline sim::SegmentChangeWorld segmentChangeWorld(Call& call) {
  return {nodeCount(call), courseRunsReverse(call), call.readS32(call.globalPointer() - kKeyRingFromGp)};
}

// The eight constants of the lateral push (gp - 0x7D10 .. gp - 0x7CF4).
inline sim::LateralPushConstants lateralPushConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - 0x7D10), call.readFloat(gp - 0x7D0C), call.readFloat(gp - 0x7D08), call.readFloat(gp - 0x7D04),
          call.readFloat(gp - 0x7D00), call.readFloat(gp - 0x7CFC), call.readFloat(gp - 0x7CF8), call.readFloat(gp - 0x7CF4)};
}

}  // namespace kamata::v1::globals
