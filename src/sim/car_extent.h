#pragma once
// How far a car reaches along the track each way, from the z lanes of its first and third footprint points (the corners the game reads it from):
// the inputs of extentGap (course.h).
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/course.h"

namespace kamata::sim {

inline CarExtent extentOf(const CarBody& body) { return {body.footprint[0].z, body.footprint[2].z}; }

}  // namespace kamata::sim
