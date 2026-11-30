#include "assets/directory_file_system.h"

#include <algorithm>
#include <fstream>
#include <system_error>

#include "assets/path.h"

namespace kamata::assets {
namespace {

namespace fs = std::filesystem;

class DirectoryFileSystem final : public FileSystem {
 public:
  explicit DirectoryFileSystem(fs::path root) : root_(std::move(root)) {}

  core::Outcome<std::optional<FileInfo>> stat(std::string_view path) override {
    using Result = core::Outcome<std::optional<FileInfo>>;
    const auto found = resolve(path);
    if (!found.ok()) return Result::failure(found.error);
    if (!found.value) return Result::success(std::nullopt);
    std::error_code ec;
    FileInfo info;
    info.isDirectory = fs::is_directory(*found.value, ec);
    if (!ec && !info.isDirectory) info.size = fs::file_size(*found.value, ec);
    if (ec) return Result::failure(pathText(*found.value) + ": " + ec.message());
    return Result::success(info);
  }

  core::Outcome<std::size_t> read(std::string_view path, std::uint64_t offset, std::span<std::uint8_t> out) override {
    using Result = core::Outcome<std::size_t>;
    const auto found = resolve(path);
    if (!found.ok()) return Result::failure(found.error);
    if (!found.value) return Result::failure("'" + std::string(path) + "' is not there");
    std::error_code ec;
    if (fs::is_directory(*found.value, ec)) return Result::failure("'" + std::string(path) + "' is a directory");
    const std::uint64_t size = fs::file_size(*found.value, ec);
    if (ec) return Result::failure(pathText(*found.value) + ": " + ec.message());
    if (offset > size) {
      return Result::failure("'" + std::string(path) + "': offset " + std::to_string(offset) + " is beyond its end at " + std::to_string(size));
    }
    const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(out.size(), size - offset));
    if (count == 0) return Result::success(0);
    std::ifstream in(*found.value, std::ios::binary);
    in.seekg(static_cast<std::streamoff>(offset));
    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(count));
    if (!in || static_cast<std::size_t>(in.gcount()) != count) {
      return Result::failure(pathText(*found.value) + ": cannot read " + std::to_string(count) + " bytes at offset " + std::to_string(offset));
    }
    return Result::success(count);
  }

  core::Outcome<std::vector<DirectoryEntry>> list(std::string_view directory) override {
    using Result = core::Outcome<std::vector<DirectoryEntry>>;
    const auto found = resolve(directory);
    if (!found.ok()) return Result::failure(found.error);
    std::error_code ec;
    if (!found.value || !fs::is_directory(*found.value, ec)) return Result::failure("'" + std::string(directory) + "' is not a directory");
    std::vector<DirectoryEntry> entries;
    for (fs::directory_iterator it(*found.value, ec), end; !ec && it != end; it.increment(ec)) {
      DirectoryEntry entry;
      entry.name = pathText(it->path().filename());
      entry.info.isDirectory = it->is_directory(ec);
      if (!ec && !entry.info.isDirectory) entry.info.size = it->file_size(ec);
      if (ec) break;
      entries.push_back(std::move(entry));
    }
    if (ec) return Result::failure(pathText(*found.value) + ": " + ec.message());
    std::sort(entries.begin(), entries.end(), [](const DirectoryEntry& a, const DirectoryEntry& b) {
      const std::string x = foldCase(a.name), y = foldCase(b.name);
      return x != y ? x < y : a.name < b.name;  // names that differ only in case (a host that tells them apart) stay in a fixed order
    });
    return Result::success(std::move(entries));
  }

 private:
  // The place on disk of a path of this file system: each component is found in its directory with case ignored, so a name that
  // differs only in case still resolves on a host that tells the cases apart. A path that is not there is a success with no
  // value; a directory that cannot be read is a failure. (A link inside the folder is followed: a path cannot leave the root by
  // its name, but the folder's own content is trusted.)
  core::Outcome<std::optional<fs::path>> resolve(std::string_view path) const {
    using Result = core::Outcome<std::optional<fs::path>>;
    const auto parts = splitPath(path);
    if (!parts.ok()) return Result::failure(parts.error);
    fs::path place = root_;
    for (const std::string& part : parts.value) {
      std::error_code ec;
      const fs::path direct = place / pathFromText(part);
      if (fs::exists(direct, ec)) {
        place = direct;
        continue;
      }
      if (ec) return Result::failure(pathText(direct) + ": " + ec.message());
      if (!fs::is_directory(place, ec)) {
        if (ec) return Result::failure(pathText(place) + ": " + ec.message());
        return Result::success(std::nullopt);  // a file has nothing below it
      }
      std::optional<fs::path> match;
      const std::string wanted = foldCase(part);
      for (fs::directory_iterator it(place, ec), end; !ec && it != end; it.increment(ec)) {
        if (foldCase(pathText(it->path().filename())) == wanted && (!match || it->path() < *match)) match = it->path();
      }
      if (ec) return Result::failure(pathText(place) + ": " + ec.message());
      if (!match) return Result::success(std::nullopt);
      place = *match;
    }
    return Result::success(std::move(place));
  }

  fs::path root_;
};

}  // namespace

core::Outcome<std::unique_ptr<FileSystem>> openDirectory(const std::filesystem::path& root) {
  using Result = core::Outcome<std::unique_ptr<FileSystem>>;
  std::error_code ec;
  if (!fs::is_directory(root, ec)) return Result::failure(pathText(root) + ": not a directory");
  return Result::success(std::make_unique<DirectoryFileSystem>(root));
}

}  // namespace kamata::assets
