#pragma once
// The file system the assets layer reads the game from: a disc image, a folder or the layers of mods over a disc
// (docs/formats/DISC_FILES.md, 2). Read-only, one interface for every source.
//
// A file system may hold a cache or a handle (a disc image does) and none is safe to share between threads: a parallel reader
// opens one per worker. Names and messages are UTF-8.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/outcome.h"
#include "core/status.h"

namespace kamata::assets {

struct FileInfo {
  bool isDirectory = false;
  std::uint64_t size = 0;  // bytes of a file; zero for a directory
};

struct DirectoryEntry {
  std::string name;  // as the source spells it
  FileInfo info;
};

class FileSystem {
 public:
  virtual ~FileSystem() = default;

  // What the path names. An absent path is a success with no value; a failure is a path that is not of the form of path.h or
  // a source that could not be read.
  virtual core::Outcome<std::optional<FileInfo>> stat(std::string_view path) = 0;

  // Reads out.size() bytes of the file from `offset`, or fewer when the file ends first, and returns how many. Fails when the
  // file is absent or a directory, or when `offset` lies beyond the end.
  virtual core::Outcome<std::size_t> read(std::string_view path, std::uint64_t offset, std::span<std::uint8_t> out) = 0;

  // The entries of a directory ("" is the root), sorted by name with case folded, so the order is the same for every source.
  virtual core::Outcome<std::vector<DirectoryEntry>> list(std::string_view directory) = 0;
};

// read() that fails on a short read.
core::Status readExactly(FileSystem& files, std::string_view path, std::uint64_t offset, std::span<std::uint8_t> out);

// The whole file.
core::Outcome<std::vector<std::uint8_t>> readWholeFile(FileSystem& files, std::string_view path);

// The size of a file; fails when the path is absent or names a directory.
core::Outcome<std::uint64_t> fileSizeOf(FileSystem& files, std::string_view path);

}  // namespace kamata::assets
