#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// camera-path-survey <disc> [--expect key=value]...: reads the selector table of the executable and parses every camera-path file of the archive (docs/formats/CAMERA_PATH.md); prints the counts of
// the shots, the point kinds and the effects records, and the digest. Exit 0, 1 an expectation differs or an entry fails, 2 usage or file error.
int runCameraPathSurvey(std::span<const std::string_view> args);

}  // namespace kamata::tool
