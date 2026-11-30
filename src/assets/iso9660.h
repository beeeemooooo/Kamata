#pragma once
// ISO 9660 over a row of sectors, as a file system (docs/formats/DISC_ISO9660.md): the subset a game disc uses.
#include <memory>

#include "assets/file_system.h"
#include "assets/sector_reader.h"

namespace kamata::assets {

// Reads the primary volume descriptor and the whole directory tree, and takes ownership of the reader. Fails, saying where, for
// a disc that has no descriptor, a block size other than 2,048, a directory that does not parse, a file in several extents or a
// tree that loops. File names lose their version suffix (";1") and a trailing '.'.
core::Outcome<std::unique_ptr<FileSystem>> openIso9660(std::unique_ptr<SectorReader> sectors);

}  // namespace kamata::assets
