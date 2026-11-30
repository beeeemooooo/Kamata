#pragma once
// The ending's pictures (K8, docs/status/k8/ending.md): the archive entry `EndingRelease::packEntry` is a pack whose sections the staff roll `0x237ED8` shows one by one, each a packed picture the game expands with
// `0x238890` and sends with `0x21FD98` (the decoder and the picture format of the New Entry opening: `readPackedPicture`). Which sections are pictures is the picture table's (`EndingRelease::pictureTable`,
// field 4 of each record up to the end record). Read from the user's disc; the host decodes one when the roll shows it (host/ending_picture_fill.h), the pack's other sections (the title cards' and the roll's
// textures) are `ending_textures.h`.
#include <cstdint>
#include <span>
#include <vector>

#include "assets/executable_image.h"
#include "assets/menu/packed_picture.h"
#include "core/outcome.h"

namespace kamata::assets {

// What the picture table names: the sections, each once, ascending, and the largest picture of its records (fields 6 and 7, the width and height the staff roll draws the picture with).
struct EndingPictureTable {
  std::vector<std::uint32_t> sections;
  std::uint32_t maxWidth = 0, maxHeight = 0;
};

// Fails for a table the image does not hold or one with no end record in its first 256 records.
core::Outcome<EndingPictureTable> readEndingPictureTable(const ExecutableImage& image, std::uint32_t pictureTable);

// The picture of `section` of the pack `pack` (the unpacked entry). Fails, naming the section, for one the pack lacks or the reader refuses.
core::Outcome<PackedPicture> readEndingPicture(std::span<const std::uint8_t> pack, std::uint32_t section);

}  // namespace kamata::assets
