#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// geometry-survey <disc> [--threads N] [--expect key=value]...: lifts every course and car model of a disc (a CHD or a folder),
// checks the invariants and prints the counts, the per-file hashes and the digest. Each --expect names a figure (courses,
// courses_lifted, cars, cars_lifted, vertices, triangles, digest) and fails the run when it differs. Exit 0 all well, 1 a problem
// or an unmet expectation, 2 usage or a disc that cannot be opened.
int runGeometrySurvey(std::span<const std::string_view> args);

}  // namespace kamata::tool
