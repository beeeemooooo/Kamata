#include "assets/menu/menu_intro_tables.h"

#include <cmath>
#include <string>

namespace kamata::assets {
namespace {

constexpr std::uint32_t kGrowStride = 0x30, kPairStride = 0x18, kPlacedStride = 0x20;
constexpr std::uint32_t kPaletteShift = 37, kPaletteMask = 0x3FFF;   // the texture word's palette block (CBP)

float texelOf(std::uint32_t word, std::uint32_t shift) { return static_cast<float>((word >> shift) & 0x3FFFu) / 16.0f; }

std::uint64_t u64At(ImageReader& reader, std::uint32_t at) { return std::uint64_t{reader.u32(at)} | std::uint64_t{reader.u32(at + 4)} << 32; }

// Reads the sprite whose texture word is at `at`, its two coordinate registers at `at + 8` and `at + 12`.
core::Outcome<IntroSprite> spriteAt(ImageReader& reader, const IntroPictures& pictures, std::uint32_t at) {
  using Result = core::Outcome<IntroSprite>;
  const std::uint64_t word = u64At(reader, at);
  const std::uint32_t uv0 = reader.u32(at + 8), uv1 = reader.u32(at + 12);
  IntroSprite sprite;
  sprite.u0 = texelOf(uv0, 0), sprite.v0 = texelOf(uv0, 16), sprite.u1 = texelOf(uv1, 0), sprite.v1 = texelOf(uv1, 16);
  sprite.picture = introPictureOf(pictures, word, uv0, uv1);
  if (sprite.picture == kNoIntroPicture) return Result::failure("the sprite record at " + std::to_string(at) + " names no cell of the opening's pictures (palette block " + std::to_string((word >> kPaletteShift) & kPaletteMask) + ")");
  return Result::success(sprite);
}

core::Outcome<IntroPlacedRecord> placedAt(ImageReader& reader, const IntroPictures& pictures, std::uint32_t at) {
  using Result = core::Outcome<IntroPlacedRecord>;
  auto sprite = spriteAt(reader, pictures, at);
  if (!sprite.ok()) return Result::failure(sprite.error);
  IntroPlacedRecord record;
  record.sprite = sprite.value;
  record.width = reader.s32(at + 0x10), record.height = reader.s32(at + 0x14), record.x = reader.s32(at + 0x18), record.y = reader.s32(at + 0x1C);
  return Result::success(record);
}

}  // namespace

std::uint8_t introPictureOf(const IntroPictures& pictures, std::uint64_t textureWord, std::uint32_t uv0, std::uint32_t uv1) {
  const std::uint32_t palette = static_cast<std::uint32_t>(textureWord >> kPaletteShift) & kPaletteMask;
  const float u0 = texelOf(uv0, 0), v0 = texelOf(uv0, 16), u1 = texelOf(uv1, 0), v1 = texelOf(uv1, 16);
  const float left = std::floor(std::fmin(u0, u1)), top = std::floor(std::fmin(v0, v1)), right = std::ceil(std::fmax(u0, u1)), bottom = std::ceil(std::fmax(v0, v1));
  for (std::size_t p = 0; p < pictures.pictures.size(); ++p) {
    for (const PackedCell& cell : pictures.pictures[p].cells) {
      if (cell.paletteBlock != palette) continue;
      if (left >= static_cast<float>(cell.x) && top >= static_cast<float>(cell.y) && right <= static_cast<float>(cell.x + cell.width + 1) && bottom <= static_cast<float>(cell.y + cell.height + 1)) return static_cast<std::uint8_t>(p);
    }
  }
  return kNoIntroPicture;
}

core::Outcome<IntroTables> readIntroTables(const ExecutableImage& image, const ReleaseInfo& release, const IntroPictures& pictures) {
  using Result = core::Outcome<IntroTables>;
  const IntroRelease& row = release.menu.intro;
  ImageReader reader(image);
  IntroTables t;
  for (std::size_t i = 0; i < t.grow.size(); ++i) {
    const std::uint32_t at = row.growTable + static_cast<std::uint32_t>(i) * kGrowStride;
    IntroGrowRecord& r = t.grow[i];
    auto grow = spriteAt(reader, pictures, at);
    if (!grow.ok()) return Result::failure(grow.error);
    auto settled = spriteAt(reader, pictures, at + 0x18);
    if (!settled.ok()) return Result::failure(settled.error);
    r.grow = grow.value, r.settled = settled.value;
    r.centreX = reader.u16(at + 0x10), r.centreY = reader.u16(at + 0x12), r.halfWidth = reader.u16(at + 0x14), r.halfHeight = reader.u16(at + 0x16);
    r.settledStart = reader.u32(at + 0x28), r.settledEnd = reader.u32(at + 0x2C);
  }
  for (std::size_t i = 0; i < t.pairs.size(); ++i) {
    const std::uint32_t at = row.pairTable + static_cast<std::uint32_t>(i) * kPairStride;
    auto sprite = spriteAt(reader, pictures, at);
    if (!sprite.ok()) return Result::failure(sprite.error);
    t.pairs[i].sprite = sprite.value;
    t.pairs[i].start = reader.u32(at + 0x10), t.pairs[i].end = reader.u32(at + 0x14);
  }
  for (std::size_t i = 0; i < t.labels.size(); ++i) {
    auto record = placedAt(reader, pictures, row.labelTable + static_cast<std::uint32_t>(i) * kPlacedStride);
    if (!record.ok()) return Result::failure(record.error);
    t.labels[i] = record.value;
  }
  for (std::size_t i = 0; i < t.panels.size(); ++i) {
    auto record = placedAt(reader, pictures, row.panelTable + static_cast<std::uint32_t>(i) * kPlacedStride);
    if (!record.ok()) return Result::failure(record.error);
    t.panels[i] = record.value;
  }
  auto corner = placedAt(reader, pictures, row.cornerRecord);
  if (!corner.ok()) return Result::failure(corner.error);
  t.corner = corner.value;
  // `0x24A9D0`'s plate: texture word 0x2003DA0665419A80 (4-bit, buffer width 6, palette block 0x1ED0), coordinate registers 0x16C80008 and 0x1A481288 [observed @ 0x24A9D0].
  constexpr std::uint64_t kPlateTexture = 0x2003DA0665419A80ull;
  constexpr std::uint32_t kPlateUv0 = 0x16C80008, kPlateUv1 = 0x1A481288;
  t.plate.u0 = texelOf(kPlateUv0, 0), t.plate.v0 = texelOf(kPlateUv0, 16), t.plate.u1 = texelOf(kPlateUv1, 0), t.plate.v1 = texelOf(kPlateUv1, 16);
  t.plate.picture = introPictureOf(pictures, kPlateTexture, kPlateUv0, kPlateUv1);
  if (t.plate.picture == kNoIntroPicture) return Result::failure("the title plate's texture names no cell of the opening's pictures");
  // `0x24BFA0` builds its record on the stack from immediates: texture word 0x2003DA0521411A80, coordinate registers 0x00080008 and 0x01081008 [observed @ 0x24BFA0].
  constexpr std::uint64_t kClosingTexture = 0x2003DA0521411A80ull;
  constexpr std::uint32_t kClosingUv0 = 0x00080008, kClosingUv1 = 0x01081008;
  t.closing.u0 = texelOf(kClosingUv0, 0), t.closing.v0 = texelOf(kClosingUv0, 16), t.closing.u1 = texelOf(kClosingUv1, 0), t.closing.v1 = texelOf(kClosingUv1, 16);
  t.closing.picture = introPictureOf(pictures, kClosingTexture, kClosingUv0, kClosingUv1);
  if (t.closing.picture == kNoIntroPicture) return Result::failure("the closing line's texture names no cell of the opening's pictures");
  for (std::uint32_t i = 0; i < 4; ++i) t.travelFrom[i] = reader.s32(row.travelFrom + 4 * i), t.travelTo[i] = reader.s32(row.travelTo + 4 * i);
  t.growStep = reader.f32(row.steps), t.smoothStep = reader.f32(row.steps + 4), t.smoothBase = reader.f32(row.steps + 8), t.colourStep = reader.f32(row.steps + 12), t.fadeStep = reader.f32(row.steps + 16);
  if (const core::Status read = reader.status(); !read.ok()) return Result::failure("the opening's sprite tables: " + read.error);
  for (const float f : {t.growStep, t.smoothStep, t.smoothBase, t.colourStep, t.fadeStep})
    if (!std::isfinite(f)) return Result::failure("a constant of the opening's layer writers is not finite");
  return Result::success(std::move(t));
}

}  // namespace kamata::assets
