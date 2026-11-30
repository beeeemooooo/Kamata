#include "assets/texture/smoke_pictures.h"

#include <string>

#include "assets/texture/chain_interpreter.h"
#include "assets/texture/course_chain.h"
#include "assets/texture/gs_image_memory.h"
#include "assets/texture/register_texture.h"

namespace kamata::assets {
namespace {

using Result = core::Outcome<SmokePictures>;

// The rows of the pictures in the textures the registers name (the region clamps of the game's sprite packets, `0x209978`: the mask is the second half of its 64 rows, the layers the second and
// the third band of 32 rows of a 128-row texture).
constexpr std::uint32_t kMaskFirstRow = 32, kLayerOneFirstRow = 64, kLayerTwoFirstRow = 96;

// The 32 rows of `source` from `firstRow`, with its palette.
core::Outcome<CpuTexture> band(const CpuTexture& source, std::uint32_t firstRow, const char* name) {
  if (!source.indexed || source.width != kSmokePictureSize || source.height < firstRow + kSmokePictureSize) {
    return core::Outcome<CpuTexture>::failure(std::string("the smoke's ") + name + " picture: the texture is " + std::to_string(source.width) + " x " + std::to_string(source.height) + (source.indexed ? "" : ", not indexed"));
  }
  CpuTexture out;
  out.width = kSmokePictureSize;
  out.height = kSmokePictureSize;
  out.indexed = true;
  out.palette = source.palette;
  const auto first = source.indices.begin() + static_cast<std::ptrdiff_t>(firstRow * kSmokePictureSize);
  out.indices.assign(first, first + static_cast<std::ptrdiff_t>(kSmokePictureSize * kSmokePictureSize));
  return core::Outcome<CpuTexture>::success(std::move(out));
}

}  // namespace

core::Outcome<SmokePictures> readSmokePictures(std::span<const std::uint8_t> entry, const SmokeRelease& release) {
  const auto chain = extractChainGifStream(entry, DirectCodes::Either);   // the file is one chain, as the HUD's sections are
  if (!chain.ok()) return Result::failure("the smoke file: " + chain.error);
  gs::ImageMemory memory;
  gs::ChainInterpreter interpreter(memory);
  if (const core::Status played = interpreter.play(chain.value); !played.ok()) return Result::failure("the smoke file's chain: " + played.error);
  // The chip's palette offset (CSA) says where in its colour cache the 16 entries of a 4-bit palette go when it loads them: the entries are always the first 16 at the palette's block, so the layers'
  // offset of 1 (a cache slot of its own beside the mask's) is not a place in memory (the layers' palette was uploaded to the block's first 16 entries).
  RegisterFields maskFields = parseTextureRegister(release.maskTex0), layerFields = parseTextureRegister(release.layerTex0);
  maskFields.paletteOffset = layerFields.paletteOffset = 0;
  const auto maskTexture = readRegisterTexture(memory, maskFields, std::nullopt);
  if (!maskTexture.ok()) return Result::failure("the smoke's mask: " + maskTexture.error);
  const auto layerTexture = readRegisterTexture(memory, layerFields, std::nullopt);
  if (!layerTexture.ok()) return Result::failure("the smoke's layers: " + layerTexture.error);
  auto mask = band(maskTexture.value, kMaskFirstRow, "mask");
  if (!mask.ok()) return Result::failure(mask.error);
  auto one = band(layerTexture.value, kLayerOneFirstRow, "first layer");
  if (!one.ok()) return Result::failure(one.error);
  auto two = band(layerTexture.value, kLayerTwoFirstRow, "second layer");
  if (!two.ok()) return Result::failure(two.error);
  SmokePictures out;
  out.mask = std::move(mask.value);
  out.layerOne = std::move(one.value);
  out.layerTwo = std::move(two.value);
  return Result::success(std::move(out));
}

core::Outcome<SmokePictures> loadSmokePictures(GameFiles& game) {
  const SmokeRelease& release = game.release().smoke;
  const auto file = game.archive().readUnpacked(release.entry);
  if (!file.ok()) return Result::failure("the smoke file (entry " + std::to_string(release.entry) + "): " + file.error);
  return readSmokePictures(file.value, release);
}

}  // namespace kamata::assets
