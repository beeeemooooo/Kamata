#pragma once
// What the assets tests share: a compressor for the format of R5.ALL (to make streams the decoder must give back), an in-memory
// sector reader and file system. No byte of the game is in any of it.
#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "assets/file_system.h"
#include "assets/path.h"
#include "assets/sector_reader.h"
#include "core/byte_io.h"

namespace kamata::assets::test {

// Packs `data` the way the decoder reads it: groups of `flagBytes` flag bytes, then literals and back references of the given
// distance width. Greedy, brute force: for small inputs only. Returns the stored form: the header and the stream.
inline std::vector<std::uint8_t> packR5(const std::vector<std::uint8_t>& data, unsigned distanceBits, unsigned flagBytes) {
  struct Item {
    bool literal;
    std::uint8_t byte;
    std::uint16_t reference;
  };
  const std::size_t window = std::size_t{1} << distanceBits;
  const std::size_t longest = std::size_t{1} << (16 - distanceBits);
  std::vector<Item> items;
  for (std::size_t at = 0; at < data.size();) {
    std::size_t bestLength = 0, bestDistance = 0;
    for (std::size_t distance = 1; distance <= std::min(window, at); ++distance) {
      std::size_t length = 0;
      while (length < longest && at + length < data.size() && data[at + length] == data[at + length - distance]) ++length;
      if (length > bestLength) {
        bestLength = length;
        bestDistance = distance;
      }
    }
    if (bestLength >= 3) {
      const std::uint16_t lengthField = static_cast<std::uint16_t>(bestLength == longest ? 0 : bestLength);
      const std::uint16_t distanceField = static_cast<std::uint16_t>(bestDistance == window ? 0 : bestDistance);
      items.push_back({false, 0, static_cast<std::uint16_t>(lengthField << distanceBits | distanceField)});
      at += bestLength;
    } else {
      items.push_back({true, data[at], 0});
      ++at;
    }
  }
  std::vector<std::uint8_t> stream;
  const std::size_t perGroup = flagBytes * 8u;
  for (std::size_t first = 0; first < items.size(); first += perGroup) {
    std::uint64_t flags = 0;
    std::vector<std::uint8_t> body;
    for (std::size_t i = 0; i < perGroup && first + i < items.size(); ++i) {
      const Item& item = items[first + i];
      if (item.literal) {
        flags |= std::uint64_t{1} << i;
        body.push_back(item.byte);
      } else {
        body.push_back(static_cast<std::uint8_t>(item.reference >> 8));
        body.push_back(static_cast<std::uint8_t>(item.reference & 0xFF));
      }
    }
    for (unsigned b = 0; b < flagBytes; ++b) stream.push_back(static_cast<std::uint8_t>(flags >> (8 * b)));
    stream.insert(stream.end(), body.begin(), body.end());
  }
  core::ByteWriter out;
  out.u8(static_cast<std::uint8_t>(distanceBits));
  out.u8(static_cast<std::uint8_t>(flagBytes));
  out.u32(static_cast<std::uint32_t>(data.size()));
  out.u32(static_cast<std::uint32_t>(stream.size()));
  out.raw(stream);
  return out.release();
}

// A disc held in memory, 2,048 bytes to the sector; sectors past the end are an error.
class MemorySectors final : public SectorReader {
 public:
  explicit MemorySectors(std::vector<std::uint8_t> bytes) : bytes_(std::move(bytes)) {}
  std::uint32_t sectorCount() const override { return static_cast<std::uint32_t>(bytes_.size() / kSectorBytes); }
  core::Status readSector(std::uint32_t sector, std::span<std::uint8_t> out) override {
    if (sector >= sectorCount()) return core::failed("sector " + std::to_string(sector) + " is outside the image");
    std::copy_n(bytes_.begin() + std::size_t{sector} * kSectorBytes, kSectorBytes, out.begin());
    return core::done();
  }

 private:
  std::vector<std::uint8_t> bytes_;
};

// A flat file system of named files held in memory (no directories).
class MemoryFiles final : public FileSystem {
 public:
  void add(const std::string& name, std::vector<std::uint8_t> bytes) { files_[foldCase(name)] = {name, std::move(bytes)}; }

  core::Outcome<std::optional<FileInfo>> stat(std::string_view path) override {
    using Result = core::Outcome<std::optional<FileInfo>>;
    const auto it = files_.find(foldCase(path));
    if (it == files_.end()) return Result::success(std::nullopt);
    return Result::success(FileInfo{false, it->second.second.size()});
  }
  core::Outcome<std::size_t> read(std::string_view path, std::uint64_t offset, std::span<std::uint8_t> out) override {
    using Result = core::Outcome<std::size_t>;
    const auto it = files_.find(foldCase(path));
    if (it == files_.end()) return Result::failure("not there");
    const auto& bytes = it->second.second;
    if (offset > bytes.size()) return Result::failure("beyond the end");
    const std::size_t count = std::min<std::size_t>(out.size(), bytes.size() - static_cast<std::size_t>(offset));
    std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(offset), count, out.begin());
    return Result::success(count);
  }
  core::Outcome<std::vector<DirectoryEntry>> list(std::string_view directory) override {
    using Result = core::Outcome<std::vector<DirectoryEntry>>;
    if (!directory.empty()) return Result::failure("no directories");
    std::vector<DirectoryEntry> entries;
    for (const auto& [key, file] : files_) entries.push_back({file.first, FileInfo{false, file.second.size()}});
    return Result::success(std::move(entries));
  }

 private:
  std::map<std::string, std::pair<std::string, std::vector<std::uint8_t>>> files_;
};

}  // namespace kamata::assets::test
