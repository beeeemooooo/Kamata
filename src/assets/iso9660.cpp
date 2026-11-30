#include "assets/iso9660.h"

#include <algorithm>
#include <cstring>
#include <set>
#include <unordered_map>

#include "assets/path.h"

namespace kamata::assets {
namespace {

constexpr std::uint32_t kDescriptorSector = 16;
constexpr std::size_t kRootRecordAt = 156;     // in the primary volume descriptor
constexpr std::size_t kBlockSizeAt = 128;
constexpr std::size_t kRecordFixedBytes = 33;  // a directory record before its name
constexpr std::uint8_t kDirectoryFlag = 0x02;
constexpr std::uint8_t kMoreExtentsFlag = 0x80;
constexpr std::uint32_t kLargestDirectoryBytes = 16u << 20;
constexpr std::size_t kDeepestDirectory = 16;

struct Node {
  bool isDirectory = false;
  std::uint32_t firstSector = 0;
  std::uint32_t bytes = 0;
  std::vector<DirectoryEntry> children;  // directories only, as written on the disc
};

std::uint32_t little32(const std::uint8_t* at) {
  return static_cast<std::uint32_t>(at[0]) | static_cast<std::uint32_t>(at[1]) << 8 | static_cast<std::uint32_t>(at[2]) << 16 |
         static_cast<std::uint32_t>(at[3]) << 24;
}

// "R5.ALL;1" is the file R5.ALL; a name with no extension ends in a '.'.
std::string cleanName(const std::uint8_t* at, std::size_t length) {
  std::string name(reinterpret_cast<const char*>(at), length);
  const std::size_t version = name.find(';');
  if (version != std::string::npos) name.resize(version);
  if (!name.empty() && name.back() == '.') name.pop_back();
  return name;
}

class Iso9660 final : public FileSystem {
 public:
  explicit Iso9660(std::unique_ptr<SectorReader> sectors) : sectors_(std::move(sectors)) {}

  core::Status readTree() {
    std::vector<std::uint8_t> sector(kSectorBytes);
    if (const core::Status s = sectors_->readSector(kDescriptorSector, sector); !s.ok()) return s;
    if (sector[0] != 1 || std::memcmp(sector.data() + 1, "CD001", 5) != 0) {
      return core::failed("sector 16 holds no ISO 9660 primary volume descriptor");
    }
    const std::uint16_t blockBytes = static_cast<std::uint16_t>(sector[kBlockSizeAt] | sector[kBlockSizeAt + 1] << 8);
    if (blockBytes != kSectorBytes) return core::failed("the volume has blocks of " + std::to_string(blockBytes) + " bytes, not 2048");
    const std::uint8_t* root = sector.data() + kRootRecordAt;
    Node rootNode;
    rootNode.isDirectory = true;
    rootNode.firstSector = little32(root + 2);
    rootNode.bytes = little32(root + 10);
    std::set<std::uint32_t> ancestors;  // the extents of the directories above the one being read
    return readDirectory("", std::move(rootNode), ancestors, 0);
  }

  core::Outcome<std::optional<FileInfo>> stat(std::string_view path) override {
    using Result = core::Outcome<std::optional<FileInfo>>;
    const auto node = find(path);
    if (!node.ok()) return Result::failure(node.error);
    if (!node.value) return Result::success(std::nullopt);
    FileInfo info;
    info.isDirectory = node.value->isDirectory;
    if (!info.isDirectory) info.size = node.value->bytes;
    return Result::success(info);
  }

  core::Outcome<std::size_t> read(std::string_view path, std::uint64_t offset, std::span<std::uint8_t> out) override {
    using Result = core::Outcome<std::size_t>;
    const auto found = find(path);
    if (!found.ok()) return Result::failure(found.error);
    if (!found.value) return Result::failure("'" + std::string(path) + "' is not on the disc");
    const Node& file = *found.value;
    if (file.isDirectory) return Result::failure("'" + std::string(path) + "' is a directory");
    if (offset > file.bytes) {
      return Result::failure("'" + std::string(path) + "': offset " + std::to_string(offset) + " is beyond its end at " + std::to_string(file.bytes));
    }
    const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(out.size(), file.bytes - offset));
    std::size_t done = 0;
    while (done < count) {
      const std::uint64_t at = offset + done;
      const std::uint32_t sector = file.firstSector + static_cast<std::uint32_t>(at / kSectorBytes);
      const std::size_t inSector = static_cast<std::size_t>(at % kSectorBytes);
      const std::size_t take = std::min<std::size_t>(count - done, kSectorBytes - inSector);
      if (take == kSectorBytes) {
        if (const core::Status s = sectors_->readSector(sector, out.subspan(done, kSectorBytes)); !s.ok()) return Result::failure(std::string(path) + ": " + s.error);
      } else {
        if (const core::Status s = sectors_->readSector(sector, partial_); !s.ok()) return Result::failure(std::string(path) + ": " + s.error);
        std::memcpy(out.data() + done, partial_.data() + inSector, take);
      }
      done += take;
    }
    return Result::success(count);
  }

  core::Outcome<std::vector<DirectoryEntry>> list(std::string_view directory) override {
    using Result = core::Outcome<std::vector<DirectoryEntry>>;
    const auto found = find(directory);
    if (!found.ok()) return Result::failure(found.error);
    if (!found.value || !found.value->isDirectory) return Result::failure("'" + std::string(directory) + "' is not a directory on the disc");
    std::vector<DirectoryEntry> entries = found.value->children;
    std::sort(entries.begin(), entries.end(),
              [](const DirectoryEntry& a, const DirectoryEntry& b) { return foldCase(a.name) < foldCase(b.name); });
    return Result::success(std::move(entries));
  }

 private:
  core::Outcome<const Node*> find(std::string_view path) const {
    using Result = core::Outcome<const Node*>;
    const auto parts = splitPath(path);
    if (!parts.ok()) return Result::failure(parts.error);
    const auto it = nodes_.find(foldCase(joinPath(parts.value)));
    return Result::success(it == nodes_.end() ? nullptr : &it->second);
  }

  // Whether the extent of a node lies inside the image (64-bit sums: a corrupt record cannot wrap onto a valid sector).
  bool fitsImage(const Node& node) const {
    return std::uint64_t{node.firstSector} + (std::uint64_t{node.bytes} + kSectorBytes - 1) / kSectorBytes <= sectors_->sectorCount();
  }

  // Reads the records of one directory and, depth first, those of the directories in it.
  core::Status readDirectory(const std::string& path, Node node, std::set<std::uint32_t>& ancestors, std::size_t depth) {
    const std::string where = path.empty() ? std::string("the root directory") : "directory '" + path + "'";
    if (depth > kDeepestDirectory) return core::failed(where + " is nested deeper than " + std::to_string(kDeepestDirectory) + " levels");
    if (node.bytes == 0 || node.bytes > kLargestDirectoryBytes) {
      return core::failed(where + " has an implausible size of " + std::to_string(node.bytes) + " bytes");
    }
    if (!fitsImage(node)) return core::failed(where + ": its extent at sector " + std::to_string(node.firstSector) + " is outside the image");
    const std::uint32_t extent = node.firstSector;
    if (!ancestors.insert(extent).second) return core::failed(where + " is its own ancestor (the tree loops)");

    std::vector<std::uint8_t> bytes((std::size_t{node.bytes} + kSectorBytes - 1) / kSectorBytes * kSectorBytes);
    for (std::size_t i = 0; i * kSectorBytes < bytes.size(); ++i) {
      const core::Status s = sectors_->readSector(node.firstSector + static_cast<std::uint32_t>(i), std::span(bytes).subspan(i * kSectorBytes, kSectorBytes));
      if (!s.ok()) return core::failed(where + ": " + s.error);
    }

    std::vector<std::pair<std::string, Node>> subdirectories;
    std::size_t at = 0;
    while (at < node.bytes) {
      const std::uint8_t length = bytes[at];
      if (length == 0) {  // no record crosses a sector: the rest of this one is padding
        at = (at / kSectorBytes + 1) * kSectorBytes;
        continue;
      }
      const std::size_t room = kSectorBytes - at % kSectorBytes;
      const std::uint8_t* record = bytes.data() + at;
      if (length < kRecordFixedBytes || length > room || kRecordFixedBytes + record[32] > length) {
        return core::failed(where + ": a record at byte " + std::to_string(at) + " does not fit its sector");
      }
      at += length;
      if (record[32] == 1 && (record[33] == 0 || record[33] == 1)) continue;  // "." and ".."
      if (record[25] & kMoreExtentsFlag) return core::failed(where + ": a file in several extents is not read");
      Node child;
      child.isDirectory = (record[25] & kDirectoryFlag) != 0;
      child.firstSector = little32(record + 2);
      child.bytes = little32(record + 10);
      const std::string name = cleanName(record + 33, record[32]);
      if (const auto component = splitPath(name); !component.ok() || component.value.size() != 1) {
        return core::failed(where + ": '" + name + "' is not a name this reads (empty, or with a separator or a ':')");
      }
      if (!child.isDirectory && !fitsImage(child)) {
        return core::failed(where + ": '" + name + "' (sector " + std::to_string(child.firstSector) + ", " + std::to_string(child.bytes) + " bytes) is outside the image");
      }
      DirectoryEntry entry;
      entry.name = name;
      entry.info.isDirectory = child.isDirectory;
      entry.info.size = child.isDirectory ? 0 : child.bytes;
      node.children.push_back(std::move(entry));
      const std::string childPath = path.empty() ? name : path + "/" + name;
      if (child.isDirectory) {
        subdirectories.emplace_back(childPath, std::move(child));
      } else if (!nodes_.emplace(foldCase(childPath), std::move(child)).second) {
        return core::failed(where + ": '" + name + "' is listed twice");
      }
    }
    if (!nodes_.emplace(foldCase(path), std::move(node)).second) {
      return core::failed(where + " has the name of another file or directory");
    }
    for (auto& [childPath, child] : subdirectories) {
      if (const core::Status s = readDirectory(childPath, std::move(child), ancestors, depth + 1); !s.ok()) return s;
    }
    ancestors.erase(extent);
    return core::done();
  }

  std::unique_ptr<SectorReader> sectors_;
  std::unordered_map<std::string, Node> nodes_;  // by the folded path; the root is ""
  std::vector<std::uint8_t> partial_ = std::vector<std::uint8_t>(kSectorBytes);
};

}  // namespace

core::Outcome<std::unique_ptr<FileSystem>> openIso9660(std::unique_ptr<SectorReader> sectors) {
  using Result = core::Outcome<std::unique_ptr<FileSystem>>;
  auto volume = std::make_unique<Iso9660>(std::move(sectors));
  if (const core::Status s = volume->readTree(); !s.ok()) return Result::failure(s.error);
  return Result::success(std::move(volume));
}

}  // namespace kamata::assets
