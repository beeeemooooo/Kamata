#pragma once
// 0x20B850 over the records: a car's contact with the edge of the course (boundary_contact.h has the arithmetic and the roles). For each of the
// four wheel points the frame of the segment (0x20B4F8) is made on the segment-frame record, and a point behind the side moves the car out along the
// normal and turns its velocity through the surface's frame. The lanes the original keeps for itself in its work record from +0x9D0 (the normal, the push,
// the angles and the turns, the velocity in the surface's frame) are read by nothing and are not kept (behaviour/scratch-census.md).
#include <cstddef>
#include <cstdint>

#include "sim/boundary_contact.h"
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/segment_frame_record.h"
#include "sim/wheel.h"

namespace kamata::sim {

// `segmentFrame()` is 0x20B4F8 on the frame record: it reads the record's position, segment and key, writes the depths and the normals, and says
// whether it found the segment. The original loops for ever when the point is in none: the stage stops there, and what it stored before is kept
// (simstate.md 7.4), and the stage returns false (7.3.1 f). The callee's adapter stores the frame record before it and reads it again after it; the car is not
// given to the callee, which writes neither (the condition is written at the adapter).
template <class Table, class SegmentFrame>
bool stepBoundaryContact(Car& car, const CarBody& body, SegmentFrameRecord& frame, float damping, Table table, SegmentFrame&& segmentFrame) {
  car.againstEdge = 0;
  const float backwardExtent = body.footprint[2].z;  // the car's backward extent, the z of the third corner of its footprint (fields-car.md: +0x78)
  if (!contactsTested(backwardExtent, car.roomLeft)) return true;
  frame.segment = static_cast<std::int32_t>(car.node);
  frame.key = car.lateral;
  for (std::size_t wheel = 0; wheel < kWheelCount; ++wheel) {
    frame.position = core::transform(car.carMatrix, body.wheelPoints[wheel]);
    if (!segmentFrame()) return false;
    const ContactSide side = contactSide(frame.depthForward, frame.depthBackward);
    if (side == ContactSide::None) continue;
    const bool forward = side == ContactSide::Forward;
    const core::Vec4& normal = forward ? frame.normalForward : frame.normalBackward;
    car.againstEdge = 1;
    car.carPosition = pushOut(normal, forward ? frame.depthForward : frame.depthBackward, car.carPosition);
    car.velocity = settleVelocity(normal, car.velocity, damping, table);
  }
  return true;
}

}  // namespace kamata::sim
