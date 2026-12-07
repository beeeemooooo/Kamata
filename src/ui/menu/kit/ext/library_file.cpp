#include "ui/menu/kit/ext/library_file.h"

namespace kamata::ui::menu::kit::ext {

namespace {
constexpr Site kFilePoll = 0x2222F4;   // the library's file poll inside `0x222258`
}

bool libraryFile(MenuKit& kit, std::uint32_t& pending, std::uint32_t* pendingFile, std::uint32_t file) {
  if (pending == 0 && pendingFile != nullptr) *pendingFile = file;
  const std::int32_t done = kit.loader(kFilePoll, LoaderFn::FileLoad, {0, static_cast<std::int32_t>(file), 0});
  if (done == 1) {
    pending = 0;
    if (pendingFile != nullptr) *pendingFile = 0xFFFFFFFFu;
    return false;
  }
  ++pending;
  return true;
}

}  // namespace kamata::ui::menu::kit::ext
