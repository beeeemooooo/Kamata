#pragma once
// A file read whole, for the test tools that skip (exit 77) when a file is not there. Test tool.
#include <cstdint>
#include <vector>

#include "host/file_bytes.h"

namespace kamata::v1 {

inline bool readFileBytes(const char* path, std::vector<std::uint8_t>& out) {
  auto bytes = host::readFileBytes(path);
  if (!bytes.ok()) return false;
  out = std::move(bytes.value);
  return true;
}

}  // namespace kamata::v1
