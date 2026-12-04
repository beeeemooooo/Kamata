#pragma once
// The names of a series of pictures written by one run (the menus' `--shots`, the footage's `--shot-range`): `<--out stem>-<name>.png`. Pure.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace kamata::host {

// `out` without a trailing ".png", a dash, `name`, ".png".
inline std::string seriesPath(const std::string& out, const std::string& name) {
  std::string stem = out;
  if (stem.size() > 4 && stem.compare(stem.size() - 4, 4, ".png") == 0) stem.resize(stem.size() - 4);
  return stem + "-" + name + ".png";
}

// The file of tick `tick`'s picture in a `--shot-range`: the tick in 6 digits, more when it needs them.
inline std::string shotRangePath(const std::string& out, std::uint64_t tick) {
  char digits[24];
  std::snprintf(digits, sizeof digits, "%06llu", static_cast<unsigned long long>(tick));
  return seriesPath(out, digits);
}

}  // namespace kamata::host
