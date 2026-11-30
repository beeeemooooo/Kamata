#pragma once
// A minimal PNG writer for the tools and the `--shot` run (RGBA8, no compression: stored deflate blocks), so that a frame can be looked at.
#include <cstdint>
#include <filesystem>
#include <span>

#include "core/status.h"

namespace kamata::core {

// Writes `rgba` (width * height * 4 bytes, rows top to bottom) to `path`. Fails with a message when the file cannot be written.
core::Status writePng(const std::filesystem::path& path, std::uint32_t width, std::uint32_t height, std::span<const std::uint8_t> rgba);

}  // namespace kamata::core
