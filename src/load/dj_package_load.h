#pragma once
// The music player's DJ package (assets/sound/dj_package.h) as the menus' sound needs it: which archive entry it is (the executable's word pair at 0x312500, `{entry, -1}`, which `0x2A3F70` hands to its
// loader) and where each of its 70 clips lies. Only the head is read (288 bytes); the clips stream from the disc as they play (D2039).
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/sound/dj_package.h"
#include "core/outcome.h"

namespace kamata::assets {
class GameFiles;
}

namespace kamata::load {

struct DjPackage {
  std::uint32_t entry = 0;
  std::vector<assets::DjClip> clips;
};

// Fails, saying why, when the executable has no such word, the archive no such entry, the entry is compressed (a range of it is not a range of the entry) or the head is refused.
core::Outcome<DjPackage> loadDjPackage(const assets::ExecutableImage& image, assets::GameFiles& game);

}  // namespace kamata::load
