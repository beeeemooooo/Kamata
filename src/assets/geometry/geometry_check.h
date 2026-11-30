#pragma once
// What must hold of any lifted geometry, whatever the model: the checks the survey and the tests run over every course and car.
// A check returns what it found wrong, one line each, empty when the geometry is sound.
#include <string>
#include <vector>

#include "assets/geometry/car_lod_tables.h"
#include "assets/geometry/car_model.h"
#include "assets/geometry/course_geometry.h"

namespace kamata::assets::geometry {

// Indices all name a vertex and come in threes; the ranges tile the index list exactly, in order, each a whole number of
// triangles; positions, colours and texture coordinates are finite; every strip batch lists a range of its own.
std::vector<std::string> checkInvariants(const PassGeometry& pass);
std::vector<std::string> checkInvariants(const CarPart& part);

// A car model against the level-of-detail tables: each part set is exactly as long as the highest part the levels name from it.
std::vector<std::string> checkCarModel(const CarModel& model, const CarLodTables& tables, unsigned modelNumber);

}  // namespace kamata::assets::geometry
