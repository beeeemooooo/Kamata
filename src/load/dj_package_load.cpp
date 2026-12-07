#include "load/dj_package_load.h"

#include <array>
#include <string>

#include "assets/game_files.h"

namespace kamata::load {

namespace {

constexpr std::uint32_t kPackageSpec = 0x312500;   // the US release's word pair `{entry, -1}` (D620: a second release needs its own row)

}  // namespace

core::Outcome<DjPackage> loadDjPackage(const assets::ExecutableImage& image, assets::GameFiles& game) {
  using Result = core::Outcome<DjPackage>;
  assets::ImageReader reader(image);
  DjPackage out;
  out.entry = reader.u32(kPackageSpec);
  if (const core::Status read = reader.status(); !read.ok()) return Result::failure("the DJ package's entry: " + read.error);
  const std::string name = "the DJ package (entry " + std::to_string(out.entry) + "): ";
  const auto entry = game.archive().entry(out.entry);
  if (!entry.ok()) return Result::failure(name + entry.error);
  if (entry.value.compressed()) return Result::failure(name + "the entry is compressed");
  std::array<std::uint8_t, assets::kDjPackageHeadBytes> head{};
  if (entry.value.storedBytes < head.size()) return Result::failure(name + "the entry is shorter than its head");
  if (const core::Status read = game.archive().readRange(out.entry, 0, head); !read.ok()) return Result::failure(name + read.error);
  auto clips = assets::readDjPackageHead(head, entry.value.storedBytes);
  if (!clips.ok()) return Result::failure(name + clips.error);
  out.clips = std::move(clips.value);
  return Result::success(std::move(out));
}

}  // namespace kamata::load
