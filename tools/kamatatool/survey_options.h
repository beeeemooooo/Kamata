#pragma once
// The command line the survey commands that read the whole disc share: `<disc> [--threads N] [--expect key=value]...`. The
// expectations are checked with `options.expectations.check`.
#include <span>
#include <string>
#include <string_view>

#include "expectations.h"

namespace kamata::tool {

struct SurveyOptions {
  std::string disc;  // a CHD or a folder
  unsigned threads = 1;
  Expectations expectations;
};

// Parses `args`; on a bad argument prints what is wrong and `usage` to stderr and returns false.
bool parseSurveyOptions(std::span<const std::string_view> args, const char* usage, SurveyOptions& options);

}  // namespace kamata::tool
