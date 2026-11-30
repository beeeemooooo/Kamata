#include "assets/texture/reflection_sources.h"

#include <string>
#include <utility>

#include "assets/texture/car_chain_bundle.h"
#include "assets/texture/chain_interpreter.h"
#include "assets/texture/gs_image_memory.h"
#include "assets/texture/register_texture.h"

namespace kamata::assets {
namespace {

using Result = core::Outcome<ReflectionSources>;

constexpr std::size_t kModeThree = 3;   // the strips of the game's mode 3 (`ReflectionRelease::stripTex0`)
static_assert(kModeThree + 1 == kReflectionStripEntries);

// The strips' pictures are read where the game's draw reads them, which is the lower half of the area below their register's height: the strips' CLAMP is a region clamp of V to
// texels 128 to 255 (`0x3FC80000008`), and the register's height is 128 (2^TH rows: 128 for both pictures) so the picture the upload filled is rows 0 to 127 and the rows the
// draw reads (the map's panorama, an alpha mask whose clear band shows the sky) are the ones after it (docs/formats/ENV_MAP.md; measured against the capture's field 4806).
core::Outcome<CpuTexture> readLowerHalf(const gs::ImageMemory& memory, RegisterFields fields) {
  const std::uint32_t height = 1u << fields.heightLog2;
  ++fields.heightLog2;
  auto both = readRegisterTexture(memory, fields, std::nullopt);
  if (!both.ok()) return both;
  CpuTexture& t = both.value;
  const std::size_t from = static_cast<std::size_t>(height) * t.width;
  const std::size_t have = t.indexed ? t.indices.size() : t.colours.size();
  if (t.height != 2 * height || have != 2 * from) return core::Outcome<CpuTexture>::failure("the strips' picture, read at twice its height, is not 2 x " + std::to_string(height) + " rows");
  if (t.indexed) t.indices.erase(t.indices.begin(), t.indices.begin() + static_cast<std::ptrdiff_t>(from));
  else t.colours.erase(t.colours.begin(), t.colours.begin() + static_cast<std::ptrdiff_t>(from));
  t.height = height;
  return both;
}

}  // namespace

core::Outcome<std::uint32_t> reflectionEntryOf(const ReleaseInfo& release, const ExecutableImage& image, std::uint32_t courseKey) {
  using Entry = core::Outcome<std::uint32_t>;
  if (courseKey >= release.reflection.courseKeys) return Entry::failure("the course key " + std::to_string(courseKey) + " has no reflection file (the table holds " + std::to_string(release.reflection.courseKeys) + " keys)");
  ImageReader reader(image);
  const std::int8_t offset = static_cast<std::int8_t>(reader.u8(release.reflection.entryTable + courseKey));
  if (const core::Status status = reader.status(); !status.ok()) return Entry::failure("the reflection file's table: " + status.error);
  if (offset < 0) return Entry::failure("the reflection file's table gives a negative offset for key " + std::to_string(courseKey));
  return Entry::success(release.reflection.firstEntry + static_cast<std::uint32_t>(offset));
}

core::Outcome<ReflectionSources> readReflectionSources(std::span<const std::uint8_t> entry, const ReflectionRelease& release) {
  constexpr std::size_t kChains = 1, kChain = 0;   // the file is a bundle of one chain
  const auto chain = carBundleChain(entry, kChains, kChain);
  if (!chain.ok()) return Result::failure("the reflection file: " + chain.error);
  gs::ImageMemory memory;
  gs::ChainInterpreter interpreter(memory);
  if (const core::Status played = interpreter.play(chain.value); !played.ok()) return Result::failure("the reflection file's chain: " + played.error);
  ReflectionSources out;
  const auto sky = readRegisterTexture(memory, parseTextureRegister(release.skyTex0), std::nullopt);
  if (!sky.ok()) return Result::failure("the reflection file's sky: " + sky.error);
  out.sky = sky.value;
  for (std::size_t mode = 1; mode < kReflectionStripEntries; ++mode) {
    const auto strips = readLowerHalf(memory, parseTextureRegister(release.stripTex0[mode]));
    if (!strips.ok()) return Result::failure("the reflection file's strips of mode " + std::to_string(mode) + ": " + strips.error);
    out.strips[mode] = strips.value;
  }
  // Mode 3's picture is the file's own when it does not depend on the memory the chain was played into: played again into a memory filled with ones, the picture and its palette read the same.
  gs::ImageMemory filled(0xFF);
  gs::ChainInterpreter again(filled);
  if (const core::Status played = again.play(chain.value); !played.ok()) return Result::failure("the reflection file's chain: " + played.error);
  const auto other = readLowerHalf(filled, parseTextureRegister(release.stripTex0[kModeThree]));
  if (!other.ok()) return Result::failure("the reflection file's strips of mode 3: " + other.error);
  out.hasModeThree = other.value.indices == out.strips[kModeThree].indices && other.value.palette == out.strips[kModeThree].palette;
  return Result::success(std::move(out));
}

core::Outcome<ReflectionSources> loadReflectionSourcesOfEntry(GameFiles& game, std::uint32_t entry) {
  const auto file = game.archive().readUnpacked(entry);
  if (!file.ok()) return Result::failure("the reflection file (entry " + std::to_string(entry) + "): " + file.error);
  return readReflectionSources(file.value, game.release().reflection);
}

core::Outcome<ReflectionSources> loadReflectionSources(GameFiles& game, const ExecutableImage& image, std::uint32_t courseKey) {
  const auto entry = reflectionEntryOf(game.release(), image, courseKey);
  if (!entry.ok()) return Result::failure(entry.error);
  return loadReflectionSourcesOfEntry(game, entry.value);
}

}  // namespace kamata::assets
