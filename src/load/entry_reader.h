#pragma once
// How the loader and the host read an archive entry: a function that returns entry `entry` unpacked (`assets::R5Archive::readUnpacked` behind a `GameFiles`, or a test's), so that what reads needs no file.
// The one alias of it (the race's loader, the sound's, the menus' late music) and the one reader over a game's archive.
#include <cstdint>
#include <functional>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {
class GameFiles;
}

namespace kamata::load {

// An archive entry, unpacked; fails for an index the archive does not have or cannot read.
using EntryReader = std::function<core::Outcome<std::vector<std::uint8_t>>(std::uint32_t entry)>;

// The reader over `game`'s archive. It holds `game` by reference: `game` must outlive it, and since a `GameFiles` is not safe to share between threads, the reader is called only on the thread that owns `game`.
EntryReader archiveEntryReader(assets::GameFiles& game);

}  // namespace kamata::load
