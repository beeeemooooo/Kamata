#pragma once
// A folder on the user's disk as a file system: the extracted disc, and the folder of a mod (docs/formats/DISC_FILES.md, 3).
#include <filesystem>
#include <memory>

#include "assets/file_system.h"

namespace kamata::assets {

// Fails when `root` is not a directory. Names are matched without regard to case, as on the disc.
core::Outcome<std::unique_ptr<FileSystem>> openDirectory(const std::filesystem::path& root);

}  // namespace kamata::assets
