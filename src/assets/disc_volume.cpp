#include "assets/disc_volume.h"

#include <system_error>

#include "assets/chd_sector_reader.h"
#include "assets/directory_file_system.h"
#include "assets/path.h"
#include "assets/iso9660.h"

namespace kamata::assets {

core::Outcome<std::unique_ptr<FileSystem>> openDiscVolume(const std::filesystem::path& disc) {
  using Result = core::Outcome<std::unique_ptr<FileSystem>>;
  std::error_code ec;
  if (std::filesystem::is_directory(disc, ec)) return openDirectory(disc);
  auto sectors = openChdSectorReader(disc);
  if (!sectors.ok()) return Result::failure(sectors.error);
  auto volume = openIso9660(std::move(sectors.value));
  if (!volume.ok()) return Result::failure(pathText(disc) + ": " + volume.error);
  return volume;
}

}  // namespace kamata::assets
