#pragma once
// Mods over the disc (plan, section 6: the layered filesystem; docs/formats/DISC_FILES.md, 4).
//
// A path is served by the first layer that has it: the mods from the first to the last, then the disc. The disc layer is the
// last and is never written, replaced or removed: a mod shadows a file of the disc and takes nothing from it. Layers are fixed
// when the object is made.
#include <memory>
#include <vector>

#include "assets/file_system.h"

namespace kamata::assets {

std::unique_ptr<FileSystem> makeLayeredFileSystem(std::unique_ptr<FileSystem> disc, std::vector<std::unique_ptr<FileSystem>> mods);

}  // namespace kamata::assets
