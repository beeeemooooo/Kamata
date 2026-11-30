#include "assets/path.h"

namespace kamata::assets {

core::Outcome<std::vector<std::string>> splitPath(std::string_view path) {
  using Result = core::Outcome<std::vector<std::string>>;
  std::vector<std::string> components;
  std::string current;
  bool pendingSeparator = false;  // the root's "/" alone is not an empty component
  auto finish = [&]() -> const char* {
    if (current.empty()) return "has an empty component";
    if (current == "." || current == "..") return "has a '.' or '..' component";
    if (current.find(':') != std::string::npos) return "has a ':' in a component";
    components.push_back(std::move(current));
    current.clear();
    return nullptr;
  };
  for (std::size_t i = 0; i < path.size(); ++i) {
    const char c = path[i];
    if (c == '/' || c == '\\') {
      if (i == 0) continue;  // a leading separator names the root
      if (const char* why = finish()) return Result::failure("path '" + std::string(path) + "' " + why);
      pendingSeparator = true;
    } else {
      current.push_back(c);
      pendingSeparator = false;
    }
  }
  if (!current.empty() || pendingSeparator) {
    if (const char* why = finish()) return Result::failure("path '" + std::string(path) + "' " + why);
  }
  return Result::success(std::move(components));
}

std::string foldCase(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

std::string joinPath(const std::vector<std::string>& components) {
  std::string out;
  for (std::size_t i = 0; i < components.size(); ++i) {
    if (i) out += '/';
    out += components[i];
  }
  return out;
}

std::string pathText(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return std::string(text.begin(), text.end());
}

std::filesystem::path pathFromText(std::string_view text) { return std::filesystem::path(std::u8string(text.begin(), text.end())); }

}  // namespace kamata::assets
