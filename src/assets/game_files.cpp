#include "assets/game_files.h"

#include "assets/directory_file_system.h"
#include "assets/path.h"
#include "assets/disc_volume.h"
#include "assets/layered_file_system.h"

namespace kamata::assets {

core::Outcome<std::unique_ptr<GameFiles>> GameFiles::open(const std::filesystem::path& disc, std::span<const std::filesystem::path> mods) {
  using Result = core::Outcome<std::unique_ptr<GameFiles>>;
  auto base = openDiscVolume(disc);
  if (!base.ok()) return Result::failure(base.error);
  std::vector<std::unique_ptr<FileSystem>> layers;
  for (const std::filesystem::path& mod : mods) {
    auto layer = openDirectory(mod);
    if (!layer.ok()) return Result::failure("mod folder: " + layer.error);
    layers.push_back(std::move(layer.value));
  }

  std::unique_ptr<FileSystem> files = makeLayeredFileSystem(std::move(base.value), std::move(layers));
  const auto release = identifyRelease(*files);
  if (!release.ok()) return Result::failure(pathText(disc) + ": " + release.error);
  auto game = fromFiles(std::move(files), *release.value);
  if (!game.ok()) return Result::failure(pathText(disc) + ": " + game.error);
  game.value->source_ = GameSource{disc, std::vector<std::filesystem::path>(mods.begin(), mods.end())};
  return game;
}

core::Outcome<std::unique_ptr<GameFiles>> GameFiles::fromFiles(std::unique_ptr<FileSystem> files, const ReleaseInfo& release) {
  using Result = core::Outcome<std::unique_ptr<GameFiles>>;
  std::unique_ptr<GameFiles> game(new GameFiles());
  game->files_ = std::move(files);
  game->release_ = &release;
  auto archive = R5Archive::open(*game->files_, release);
  if (!archive.ok()) return Result::failure(archive.error);
  game->archive_ = std::move(archive.value);
  return Result::success(std::move(game));
}

}  // namespace kamata::assets
