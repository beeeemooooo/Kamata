#include "assets/layered_file_system.h"

#include <map>

#include "assets/path.h"

namespace kamata::assets {
namespace {

class LayeredFileSystem final : public FileSystem {
 public:
  LayeredFileSystem(std::unique_ptr<FileSystem> disc, std::vector<std::unique_ptr<FileSystem>> mods) {
    layers_ = std::move(mods);
    layers_.push_back(std::move(disc));
  }

  core::Outcome<std::optional<FileInfo>> stat(std::string_view path) override {
    using Result = core::Outcome<std::optional<FileInfo>>;
    const auto answer = answerFor(path);
    if (!answer.ok()) return Result::failure(answer.error);
    if (!answer.value) return Result::success(std::nullopt);
    return Result::success(answer.value->info);
  }

  core::Outcome<std::size_t> read(std::string_view path, std::uint64_t offset, std::span<std::uint8_t> out) override {
    using Result = core::Outcome<std::size_t>;
    const auto answer = answerFor(path);
    if (!answer.ok()) return Result::failure(answer.error);
    if (!answer.value) return Result::failure("'" + std::string(path) + "' is not in any layer");
    return answer.value->layer->read(path, offset, out);
  }

  core::Outcome<std::vector<DirectoryEntry>> list(std::string_view directory) override {
    using Result = core::Outcome<std::vector<DirectoryEntry>>;
    const auto answer = answerFor(directory);
    if (!answer.ok()) return Result::failure(answer.error);
    if (!answer.value || !answer.value->info.isDirectory) return Result::failure("'" + std::string(directory) + "' is not a directory in any layer");

    // The directory is the union of the layers that have it as a directory, from the first down to a layer that has a file there.
    std::map<std::string, DirectoryEntry> merged;  // by folded name; the first layer to name an entry keeps it
    for (auto& layer : layers_) {
      const auto info = layer->stat(directory);
      if (!info.ok()) return Result::failure(info.error);
      if (!info.value) continue;
      if (!info.value->isDirectory) break;
      auto entries = layer->list(directory);
      if (!entries.ok()) return entries;
      for (DirectoryEntry& entry : entries.value) merged.emplace(foldCase(entry.name), std::move(entry));
    }
    std::vector<DirectoryEntry> out;
    out.reserve(merged.size());
    for (auto& [key, entry] : merged) out.push_back(std::move(entry));
    return Result::success(std::move(out));
  }

 private:
  struct Answer {
    FileSystem* layer = nullptr;
    FileInfo info;
  };

  // The first layer that has the path, unless something above it in the path is a file in the layer that answers for that: a
  // file shadows the whole of a directory of the same name below it.
  core::Outcome<std::optional<Answer>> answerFor(std::string_view path) {
    using Result = core::Outcome<std::optional<Answer>>;
    const auto parts = splitPath(path);
    if (!parts.ok()) return Result::failure(parts.error);
    for (std::size_t length = 1; length < parts.value.size(); ++length) {
      const std::vector<std::string> ancestor(parts.value.begin(), parts.value.begin() + static_cast<std::ptrdiff_t>(length));
      const auto above = firstLayerWith(joinPath(ancestor));
      if (!above.ok()) return Result::failure(above.error);
      if (above.value && !above.value->info.isDirectory) return Result::success(std::nullopt);
    }
    return firstLayerWith(path);
  }

  core::Outcome<std::optional<Answer>> firstLayerWith(std::string_view path) {
    using Result = core::Outcome<std::optional<Answer>>;
    for (auto& layer : layers_) {
      const auto info = layer->stat(path);
      if (!info.ok()) return Result::failure(info.error);
      if (info.value) return Result::success(Answer{layer.get(), *info.value});
    }
    return Result::success(std::nullopt);
  }

  std::vector<std::unique_ptr<FileSystem>> layers_;  // mods first, the disc last
};

}  // namespace

std::unique_ptr<FileSystem> makeLayeredFileSystem(std::unique_ptr<FileSystem> disc, std::vector<std::unique_ptr<FileSystem>> mods) {
  return std::make_unique<LayeredFileSystem>(std::move(disc), std::move(mods));
}

}  // namespace kamata::assets
