#pragma once
// R5.ALL as a row of numbered entries (docs/formats/R5_ALL.md): the table read from the executable, the entries read from the
// archive file and unpacked. An entry is known by its index; the archive has no names.
//
// The archive reads through a FileSystem it does not own, which must outlive it. Not safe to share between threads.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "assets/file_system.h"
#include "assets/r5_table.h"
#include "assets/release.h"

namespace kamata::assets {

class R5Archive {
 public:
  // Reads the table from the release's executable and finds the archive file.
  static core::Outcome<std::unique_ptr<R5Archive>> open(FileSystem& files, const ReleaseInfo& release);

  // The whole table, for the tools that walk every entry (the survey).
  const R5Table& table() const { return table_; }

  // One entry's sizes: where it is, how many bytes it stores and how many it is once unpacked. Fails for an index outside the table.
  core::Outcome<R5Entry> entry(std::size_t index) const;

  // Whether the entry's sectors lie inside the archive file.
  core::Status checkLocated(std::size_t index) const;

  // The bytes the archive holds for an entry, packed or not.
  core::Outcome<std::vector<std::uint8_t>> readStored(std::size_t index);

  // A range of the entry itself, with no unpacking: `offset` and `out.size()` must lie inside it. A compressed entry is refused
  // (its stored bytes are not the entry: read it whole with readUnpacked).
  core::Status readRange(std::size_t index, std::uint32_t offset, std::span<std::uint8_t> out);

  // The entry itself: its stored bytes, or those unpacked.
  core::Outcome<std::vector<std::uint8_t>> readUnpacked(std::size_t index);

 private:
  R5Archive(FileSystem& files, std::string archivePath) : files_(files), archivePath_(std::move(archivePath)) {}

  // Reads stored bytes of a located entry, whether packed or not.
  core::Status readStoredBytes(std::size_t index, std::uint32_t offset, std::span<std::uint8_t> out);

  FileSystem& files_;
  std::string archivePath_;
  R5Table table_;
  std::uint64_t archiveBytes_ = 0;  // the archive file's size
};

}  // namespace kamata::assets
