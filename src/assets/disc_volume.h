#pragma once
// A disc as the file system of its volume: a folder of extracted files, or a CHD image read through ISO 9660. No release is
// identified here, so any disc opens (docs/formats/DISC_FILES.md, 3).
#include <filesystem>
#include <memory>

#include "assets/file_system.h"

namespace kamata::assets {

// A directory is read as a folder; anything else as a CHD. Fails, saying why and naming the path.
core::Outcome<std::unique_ptr<FileSystem>> openDiscVolume(const std::filesystem::path& disc);

}  // namespace kamata::assets
