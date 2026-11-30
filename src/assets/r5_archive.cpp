#include "assets/r5_archive.h"

#include <string>

#include "assets/r5_compression.h"

namespace kamata::assets {

core::Outcome<std::unique_ptr<R5Archive>> R5Archive::open(FileSystem& files, const ReleaseInfo& release) {
  using Result = core::Outcome<std::unique_ptr<R5Archive>>;
  const std::string executable(release.bootExecutable);
  std::vector<std::uint8_t> raw((std::size_t{release.archiveEntryCount} + 1) * kR5TableEntryBytes);
  if (const core::Status read = readExactly(files, executable, release.archiveTableOffset, raw); !read.ok()) {
    return Result::failure("the archive table in " + executable + ": " + read.error);
  }
  auto table = parseR5Table(raw, release.archiveEntryCount);
  if (!table.ok()) return Result::failure(executable + ": " + table.error);
  const auto size = fileSizeOf(files, release.archive);
  if (!size.ok()) return Result::failure(size.error);

  std::unique_ptr<R5Archive> archive(new R5Archive(files, std::string(release.archive)));
  archive->table_ = std::move(table.value);
  archive->archiveBytes_ = size.value;
  return Result::success(std::move(archive));
}

core::Outcome<R5Entry> R5Archive::entry(std::size_t index) const {
  using Result = core::Outcome<R5Entry>;
  if (index >= table_.entries.size()) {
    return Result::failure("entry " + std::to_string(index) + " is not in the table of " + std::to_string(table_.entries.size()));
  }
  return Result::success(table_.entries[index]);
}

core::Status R5Archive::checkLocated(std::size_t index) const {
  const auto found = entry(index);
  if (!found.ok()) return core::failed(found.error);
  const R5Entry* e = &found.value;
  const std::uint64_t end = (std::uint64_t{e->firstSector} + e->sectorCount) * kR5SectorBytes;
  if (end > archiveBytes_) {
    return core::failed("entry " + std::to_string(index) + " ends at byte " + std::to_string(end) + ", past the end of " + archivePath_ + " at " + std::to_string(archiveBytes_));
  }
  return core::done();
}

core::Status R5Archive::readRange(std::size_t index, std::uint32_t offset, std::span<std::uint8_t> out) {
  if (const core::Status located = checkLocated(index); !located.ok()) return located;
  const R5Entry& e = table_.entries[index];
  if (e.compressed()) return core::failed("entry " + std::to_string(index) + " is compressed: a range of it is read from the whole, with readUnpacked");
  return readStoredBytes(index, offset, out);
}

core::Status R5Archive::readStoredBytes(std::size_t index, std::uint32_t offset, std::span<std::uint8_t> out) {
  const R5Entry& e = table_.entries[index];
  if (std::uint64_t{offset} + out.size() > e.storedBytes) {
    return core::failed("entry " + std::to_string(index) + " stores " + std::to_string(e.storedBytes) + " bytes; a read of " + std::to_string(out.size()) + " at " + std::to_string(offset) + " goes past them");
  }
  const core::Status read = readExactly(files_, archivePath_, std::uint64_t{e.firstSector} * kR5SectorBytes + offset, out);
  if (!read.ok()) return core::failed("entry " + std::to_string(index) + ": " + read.error);
  return core::done();
}

core::Outcome<std::vector<std::uint8_t>> R5Archive::readStored(std::size_t index) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  if (const core::Status located = checkLocated(index); !located.ok()) return Result::failure(located.error);
  std::vector<std::uint8_t> bytes(table_.entries[index].storedBytes);
  if (const core::Status read = readStoredBytes(index, 0, bytes); !read.ok()) return Result::failure(read.error);
  return Result::success(std::move(bytes));
}

core::Outcome<std::vector<std::uint8_t>> R5Archive::readUnpacked(std::size_t index) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  auto stored = readStored(index);
  if (!stored.ok() || !table_.entries[index].compressed()) return stored;
  auto unpacked = unpackR5(stored.value, table_.entries[index].unpackedBytes);
  if (!unpacked.ok()) return Result::failure("entry " + std::to_string(index) + ": " + unpacked.error);
  return unpacked;
}

}  // namespace kamata::assets
