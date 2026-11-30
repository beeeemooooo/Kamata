#pragma once
// 0x207570 over the records: the car's angles move by the change the body step hands it (orientation_step.h has the arithmetic and the roles).
// The original's intermediate directions, frames and angles stay in its work record, where nothing reads them (behaviour/scratch-census.md).
#include "core/vec4.h"
#include "sim/car_record.h"
#include "sim/orientation_step.h"

namespace kamata::sim {

// The angles in and out are the car's `angles`; `change` is the rounded change of angle the body step made. The aim of 0x207438 is inside the kernel.
template <class Table>
void stepOrientation(Car& car, const core::Vec4& change, const OrientationLimits& limits, Table table) {
  car.angles = orientationStep({.angles = car.angles, .change = change, .limitFirst = limits.first, .limitSecond = limits.second}, table);
}

}  // namespace kamata::sim
