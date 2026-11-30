#pragma once
// The survey of R5.ALL (docs/formats/R5_ALL.md, 6): every entry located, read and, when compressed, unpacked, counted and hashed.
// The counts are what the gate of K2 asserts ("N of N").
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "core/outcome.h"

namespace kamata::assets {

struct ArchiveSurvey {
  std::uint32_t entries = 0;
  std::uint32_t located = 0;     // entries whose sectors lie inside the archive file
  std::uint32_t compressed = 0;  // entries whose stored size differs from their unpacked size
  std::uint32_t decoded = 0;     // compressed entries that were read and unpacked to their exact size using all their packed bytes
  std::uint32_t readable = 0;    // entries read, unpacked when compressed, to the size the table gives
  std::uint64_t storedBytes = 0;
  std::uint64_t unpackedBytes = 0;
  // The hash of the entries' hashes, taken in index order: equal for the same bytes whatever the thread count and whichever
  // source (CHD or folder) the disc was read from.
  std::uint64_t digest = 0;
  std::vector<std::string> problems;  // one per entry that failed, in index order
};

// Makes one game to read from; called once per thread, from several threads at once, since a reader is not shared.
using GameOpener = std::function<core::Outcome<std::unique_ptr<GameFiles>>()>;

// Surveys the archive of the games `open` makes. The entries are cut into fixed contiguous blocks of about equal work, one per
// thread, each thread opens its own game, and the results are reduced in index order. Fails only when a game cannot be opened.
core::Outcome<ArchiveSurvey> surveyArchive(const GameOpener& open, unsigned threads);

// The same over the disc at `disc` (a folder or a CHD).
core::Outcome<ArchiveSurvey> surveyArchive(const std::filesystem::path& disc, unsigned threads);

}  // namespace kamata::assets
