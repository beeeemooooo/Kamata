#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// smoke-art <disc> [--out folder] [--expect key=value]...: plays the common file's race section and reads the smoke's three pictures out of it (docs/formats/SMOKE.md 1). Prints the sizes and a digest;
// with --out writes each picture as a PNG for looking at. Exit 0, 1 an expectation differs, 2 usage or file error.
int runSmokeArt(std::span<const std::string_view> args);

}  // namespace kamata::tool
