#pragma once
// A path as UTF-8 text and back (ours, the portable launch: docs/status/k8/portable-launch.md): the program's arguments (SDL gives them as UTF-8), kamata.ini's values and the log's lines are UTF-8,
// while a path's narrow form on Windows is the system's code page, which cannot hold every character and throws on one it cannot. Paths stay `std::filesystem::path` and cross to text here only.
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace kamata::host {

std::filesystem::path pathFromUtf8(std::string_view text);
std::string utf8Of(const std::filesystem::path& path);

// The narrow form the rest of the program opens files with (the system's code page on Windows); none when the path holds a character that code page cannot.
std::optional<std::string> narrowPathOf(const std::filesystem::path& path);

}  // namespace kamata::host
