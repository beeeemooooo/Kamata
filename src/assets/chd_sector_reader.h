#pragma once
// The data track of a CD image in CHD format as a row of sectors (docs/formats/DISC_CHD.md). The only file that sees libchdr.
#include <filesystem>
#include <memory>

#include "assets/sector_reader.h"
#include "core/outcome.h"

namespace kamata::assets {

// Opens `path`, finds the first track and checks it is a data track whose sectors this reads. Fails, saying why, for a file
// that is not a CHD, a CHD that is not a CD image (a DVD, for one), a first track that is audio, or damaged data.
core::Outcome<std::unique_ptr<SectorReader>> openChdSectorReader(const std::filesystem::path& path);

}  // namespace kamata::assets
