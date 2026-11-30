#pragma once
// The engines the car select shows (K8 R1 part 4, docs/formats/MENU_ENGINE.md): R5.ALL entries `MenuEngineRelease::firstEntry + n`, files of the "viewer" family. Word 0 is the section count, 2; word 1 the offset of a part set (the
// car part builder `0x222EB8` draws its parts: the same format as a car's or a scenery object's, docs/formats/CAR_MODEL.md 1) and word 2 the offset of the texture chain that goes up to the file's end (word 3), the same kind of
// chain a scenery type's entry is. The pictures are cut to the rectangle the parts sample and the parts' coordinates moved into it, as a scenery type's are (`liftScenery`). Load-time and stateless (D55).
#include <cstdint>
#include <span>

#include "assets/game_files.h"
#include "assets/render_assets.h"
#include "core/outcome.h"

namespace kamata::assets {

// Lifts one engine file as the disc stores it. Fails, saying what, for a file whose header is not the family's, a part set that does not lift, a block of type 10 to 16 (they take a car's table colour), a chain that does not
// play and a key it did not write.
core::Outcome<RenderMenuModel> liftMenuEngine(std::span<const std::uint8_t> file, unsigned threads);

// The same model split over two entries (playtest 4, docs/formats/MENU_ENGINE.md 4): `partSet` is a bare part set (its offsets from the entry's start, the relocation `0x2224E8` makes) and `chain` the next entry,
// its texture chain. The awards (trophies and medals, entries 0x280 + 2 n and 0x281 + 2 n) and the status report's new engine (0x24A + 2 n, 0x24B + 2 n) are stored so. Fails as `liftMenuEngine` does.
core::Outcome<RenderMenuModel> liftMenuModel(std::span<const std::uint8_t> partSet, std::span<const std::uint8_t> chain, unsigned threads);

// Reads the two entries `first` and `first + 1` of `game` and lifts them (`liftMenuModel`). Fails, naming the entry.
core::Outcome<RenderMenuModel> readMenuModel(GameFiles& game, std::uint32_t first, unsigned threads);

}  // namespace kamata::assets
