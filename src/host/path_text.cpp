#include "host/path_text.h"

#include <system_error>

namespace kamata::host {

std::filesystem::path pathFromUtf8(std::string_view text) { return std::filesystem::path(std::u8string(text.begin(), text.end())); }

std::string utf8Of(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return std::string(text.begin(), text.end());
}

std::optional<std::string> narrowPathOf(const std::filesystem::path& path) {
  try {
    std::string narrow = path.string();
    if (std::filesystem::path(narrow) != path) return std::nullopt;   // a character the code page replaced with another
    return narrow;
  } catch (const std::system_error&) {
    return std::nullopt;
  }
}

}  // namespace kamata::host
