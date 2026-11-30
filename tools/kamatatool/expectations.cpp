#include "expectations.h"

#include <cstdio>

#include "command.h"

namespace kamata::tool {

bool Expectations::add(std::string_view pair) {
  const std::size_t equals = pair.find('=');
  if (equals == std::string_view::npos || equals == 0) {
    std::fprintf(stderr, "kamatatool: --expect wants key=value, got '%s'\n", std::string(pair).c_str());
    return false;
  }
  list_.push_back({std::string(pair.substr(0, equals)), std::string(pair.substr(equals + 1))});
  return true;
}

int Expectations::check(const std::function<std::string(const std::string&)>& figure, int exitCode) const {
  for (const Expectation& e : list_) {
    const std::string got = figure(e.key);
    if (got.empty()) {
      std::fprintf(stderr, "kamatatool: --expect: no figure called '%s'\n", e.key.c_str());
      return kExitError;
    }
    if (got != e.value) {
      std::printf("EXPECTATION FAILED: %s is %s, expected %s\n", e.key.c_str(), got.c_str(), e.value.c_str());
      exitCode = kExitDiffers;
    }
  }
  return exitCode;
}

}  // namespace kamata::tool
