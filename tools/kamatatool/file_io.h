#pragma once
// Whole-file reads and writes for the tool's commands. The only file I/O of kamatatool's
// commands lives here, so the formats in src/core stay free of it.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/outcome.h"

namespace kamata::tool {

core::Outcome<std::vector<std::uint8_t>> readFile(const std::string& path);

// Whole-file write; the outcome's value is the number of bytes written.
core::Outcome<std::size_t> writeFile(const std::string& path, const std::vector<std::uint8_t>& bytes);

}  // namespace kamata::tool
