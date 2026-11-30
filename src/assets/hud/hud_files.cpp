#include "assets/hud/hud_files.h"

#include <string>

namespace kamata::assets {
namespace {

constexpr std::int32_t kFirstTailWord = 24;  // words 24 and 25 are the release row's; the others are the executable's


core::Outcome<std::uint32_t> entryOf(ImageReader& reader, const HudRelease& release, std::size_t table, std::int32_t kind, std::uint32_t firstEntry) {
  using Result = core::Outcome<std::uint32_t>;
  std::int32_t word = 0;
  if (kind >= kFirstTailWord && kind < kFirstTailWord + 2) {
    word = release.kindTail[table][static_cast<std::size_t>(kind - kFirstTailWord)];
  } else {
    word = reader.s32(release.kindTables[table] + 4u * static_cast<std::uint32_t>(kind));
  }
  if (word < 0) return Result::failure("table " + std::to_string(table) + " holds no file for the HUD kind " + std::to_string(kind));
  return Result::success(firstEntry + static_cast<std::uint32_t>(word));
}

}  // namespace

// The needle file is loaded for the kinds the game's own test names: below 6, and 12 up to 21 but for 19 (0x13); the others load a tachometer file.
bool loadsNeedleFile(std::int32_t kind) { return kind < 6 || (kind > 11 && kind != 0x13 && kind < 0x16); }

core::Outcome<HudFiles> hudFilesOfKind(const ExecutableImage& image, const HudRelease& release, std::int32_t kind) {
  using Result = core::Outcome<HudFiles>;
  if (!isHudKind(kind)) return Result::failure("the HUD kind " + std::to_string(kind) + " is outside 0 to " + std::to_string(kLargestHudKind) + " and is not the two-player kind " + std::to_string(kTwoPlayerHudKind));
  ImageReader reader(image);
  HudFiles files;
  files.kind = kind;
  files.first = kind == kTwoPlayerHudKind ? FirstFile::None : loadsNeedleFile(kind) ? FirstFile::Needle : FirstFile::Tachometer;
  const auto first = !files.hasFirstFile() ? core::Outcome<std::uint32_t>::success(0) : files.firstIsNeedleFile() ? entryOf(reader, release, 0, kind, release.firstNeedleEntry) : entryOf(reader, release, 1, kind, release.firstTachometerEntry);
  const auto panelA = entryOf(reader, release, 2, kind, release.firstPanelEntry);
  const auto panelB = entryOf(reader, release, 3, kind, release.firstPanelEntry);
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  if (!first.ok()) return Result::failure(first.error);
  if (!panelA.ok()) return Result::failure(panelA.error);
  if (!panelB.ok()) return Result::failure(panelB.error);
  files.firstEntry = first.value;
  files.panelEntries[0] = panelA.value;
  files.panelEntries[1] = panelB.value;
  return Result::success(files);
}

core::Outcome<std::array<std::int32_t, kRevBandWords>> readHudRevBands(const ExecutableImage& image, const HudRelease& release) {
  using Result = core::Outcome<std::array<std::int32_t, kRevBandWords>>;
  constexpr std::size_t kTableWords = 24;
  ImageReader reader(image);
  std::array<std::int32_t, kRevBandWords> bands{};
  for (std::size_t i = 0; i < kTableWords; ++i) bands[i] = reader.s32(release.revBandTable + 4u * static_cast<std::uint32_t>(i));
  bands[kTableWords] = kRevBandWord24;
  bands[kTableWords + 1] = kRevBandWord25;
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  return Result::success(bands);
}

core::Outcome<std::vector<HudSprite>> readHudSprites(const ExecutableImage& image, const HudRelease& release) { return readSpriteRecords(image, release.spriteTable, release.spriteCount); }

}  // namespace kamata::assets
