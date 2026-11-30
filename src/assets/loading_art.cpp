#include "assets/loading_art.h"

#include <cmath>
#include <string>
#include <utility>

namespace kamata::assets {
namespace {

using Result = core::Outcome<LoadingArt>;

constexpr std::uint32_t kPieceBytes = 32;
constexpr std::uint32_t kTextureWordBlockMask = 0x3FFF, kTextureWordPaletteShift = 37;   // the chip's TEX0 fields (buffer base, palette base)

}  // namespace

core::Outcome<LoadingArt> readLoadingArt(const ExecutableImage& image, const ReleaseInfo& release) {
  const LoadingRelease& at = release.loading;
  const auto run = readPictureRun(image, at.artChain, "the loading screen's picture");
  if (!run.ok()) return Result::failure(run.error);
  if (run.value.pictures.size() != 1 || !run.value.pictures[0].texture.indexed || run.value.pictures[0].texture.palette.size() < 16) {
    return Result::failure("the loading screen's picture: the run is not one indexed picture");
  }
  LoadingArt art;
  art.picture = run.value.pictures[0];
  const std::uint32_t width = art.picture.texture.width, height = art.picture.texture.height;

  ImageReader reader(image);
  const std::uint32_t gp = release.loader.globalPointer;
  std::uint64_t textureWord = 0;
  for (std::uint32_t i = 0; i < kLoadingPieces; ++i) {
    const std::uint32_t base = at.pieceTable + kPieceBytes * i;
    const std::uint64_t texture = static_cast<std::uint64_t>(reader.u32(base)) | (static_cast<std::uint64_t>(reader.u32(base + 4)) << 32);
    LoadingPieceWords& piece = art.words.pieces[i];
    piece.u = static_cast<std::int16_t>(reader.u16(base + 8));
    piece.v = static_cast<std::int16_t>(reader.u16(base + 10));
    piece.width = static_cast<std::int16_t>(reader.u16(base + 12));
    piece.height = static_cast<std::int16_t>(reader.u16(base + 14));
    piece.anchorX = static_cast<std::int16_t>(reader.u16(base + 16));
    piece.anchorY = static_cast<std::int16_t>(reader.u16(base + 18));
    piece.centreX = reader.u16(base + 20);
    piece.centreY = reader.u16(base + 22);
    piece.threshold = static_cast<std::int16_t>(reader.u16(base + 24));
    if (!reader.status().ok()) return Result::failure("the loading screen's pieces: " + reader.status().error);
    const std::string name = "the loading screen's piece " + std::to_string(i);
    if (piece.width <= 0 || piece.height <= 0 || piece.u < 0 || piece.v < 0 || piece.u + piece.width > static_cast<std::int32_t>(width * 16) || piece.v + piece.height > static_cast<std::int32_t>(height * 16)) {
      return Result::failure(name + " is empty or reads outside the picture");
    }
    if (i == 0) textureWord = texture;
    const std::uint32_t block = static_cast<std::uint32_t>(texture & kTextureWordBlockMask), paletteBlock = static_cast<std::uint32_t>((texture >> kTextureWordPaletteShift) & kTextureWordBlockMask);
    if (texture != textureWord || block != art.picture.block || paletteBlock != art.picture.paletteBlock) return Result::failure(name + " names a texture that is not the run's picture");
  }

  for (std::uint32_t row = 0; row < kLoadingCurveRows; ++row) {
    for (std::uint32_t k = 0; k < 4; ++k) art.words.curve[row][k] = reader.f32(at.curve + 16 * row + 4 * k);
  }
  art.words.scaleStep = reader.f32(gp - at.scaleStep);
  art.words.scaleBase = reader.f32(gp - at.scaleBase);
  art.words.growStep = reader.f32(gp - at.growStep);
  if (!reader.status().ok()) return Result::failure("the loading screen's constants: " + reader.status().error);
  for (const auto& row : art.words.curve) {
    for (const float word : row) {
      if (!std::isfinite(word)) return Result::failure("the loading screen's curve holds a number that is not finite");
    }
  }
  // Rows 1 to 3 are interpolated into from the one before: their span is the divisor and their key rises (the first row is the curve's value at progress 0).
  for (std::uint32_t row = 1; row < kLoadingCurveRows; ++row) {
    if (!(art.words.curve[row][2] > 0.0f) || !(art.words.curve[row][3] > art.words.curve[row - 1][3])) return Result::failure("the loading screen's curve does not rise");
  }
  for (const float word : {art.words.scaleStep, art.words.scaleBase, art.words.growStep}) {
    if (!std::isfinite(word)) return Result::failure("a float of the loading screen's layers is not finite");
  }
  return Result::success(std::move(art));
}

}  // namespace kamata::assets
