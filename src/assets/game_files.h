#pragma once
// The game as the program finds it: the disc (a CHD or an extracted folder) with the folders of the mods over it, the release it
// is, and its archive. What a loader opens first.
//
// Not safe to share between threads: a parallel reader opens one per worker.
#include <filesystem>
#include <memory>
#include <span>

#include "assets/file_system.h"
#include "assets/r5_archive.h"
#include "assets/release.h"

namespace kamata::assets {

class GameFiles {
 public:
  // `disc` is a folder with the disc's files or a CHD image of the disc; `mods` are folders that shadow files of the disc, the
  // first folder before the later ones. Fails, saying which step and why: a disc that cannot be read, a release no row of the
  // release table knows, an archive table that is not what the release says.
  static core::Outcome<std::unique_ptr<GameFiles>> open(const std::filesystem::path& disc, std::span<const std::filesystem::path> mods = {});

  // The game over a file system that is already made (a test's, a tool's): `release` says where its archive is and must outlive
  // the object. Fails when the archive table is not what the release says.
  static core::Outcome<std::unique_ptr<GameFiles>> fromFiles(std::unique_ptr<FileSystem> files, const ReleaseInfo& release);

  FileSystem& files() { return *files_; }
  const ReleaseInfo& release() const { return *release_; }
  R5Archive& archive() { return *archive_; }

 private:
  GameFiles() = default;

  std::unique_ptr<FileSystem> files_;
  const ReleaseInfo* release_ = nullptr;
  std::unique_ptr<R5Archive> archive_;
};

}  // namespace kamata::assets
