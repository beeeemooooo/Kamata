#include "host/card_export.h"

#include <filesystem>

#include "host/file_bytes.h"

namespace kamata::host {

core::Status exportCardFolder(const std::string& folder, const std::string& dataFileName, const Careers& careers, const IconSets& icons) {
  const auto data = exportGameSave(careers);
  if (!data.ok()) return core::failed(data.error);
  // The icon flag is the byte at 0x69D0 of the file just made (SAVE.md 2); read it back so that the choice is the file's, not a second rule.
  const IconSet& set = icons[data.value[0x69D0] != 0 ? 1 : 0];
  if (set.iconSys.empty() || set.icons[0].empty() || set.icons[1].empty() || set.icons[2].empty()) return core::failed("the icon set is empty");

  const std::filesystem::path dir(folder);
  const struct {
    std::string name;
    const std::vector<std::uint8_t>* bytes;
  } files[] = {{"icon.sys", &set.iconSys}, {"icon1.ico", &set.icons[0]}, {"icon2.ico", &set.icons[1]}, {"icon3.ico", &set.icons[2]}, {dataFileName, &data.value}};
  for (const auto& f : files) {
    const core::Status written = writeFileBytes((dir / f.name).string(), *f.bytes);
    if (!written.ok()) return written;
  }
  return core::done();
}

}  // namespace kamata::host
