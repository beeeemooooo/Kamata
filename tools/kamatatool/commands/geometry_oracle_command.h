#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// geometry-oracle <loads folder> <disc>: for every post-load image the oracle dumped (one sub-folder per load: load.txt,
// reads.tsv, heapA.bin; docs/research/k2-oracle-dumps.md), lifts the course and the car models the load read straight from the
// image, as the loader left them (pointers relocated), and compares each with the same entry lifted from the disc as stored
// (hashes and counts). Exit 0 all equal, 1 a difference, 2 usage or an unreadable folder or disc.
int runGeometryOracle(std::span<const std::string_view> args);

}  // namespace kamata::tool
