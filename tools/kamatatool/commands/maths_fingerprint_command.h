#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// maths-fingerprint: prints mathsFingerprint() of this build.
int runMathsFingerprint(std::span<const std::string_view> args);

}  // namespace kamata::tool
