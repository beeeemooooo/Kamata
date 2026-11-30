#pragma once
// Paths inside a file system of the assets layer (docs/formats/DISC_FILES.md, 1).
//
// A path is components joined by '/' ('\' counts as '/'), relative to the root of the file system. The root is "" or "/".
// A component is never empty, ".", ".." or contains a ':'; a path never leaves the root. Case does not matter: compare folded.
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

// The components of a path, as written. Fails, saying why, for anything that is not a path of this form.
core::Outcome<std::vector<std::string>> splitPath(std::string_view path);

// ASCII lower case: the comparison key of a component or a whole path.
std::string foldCase(std::string_view text);

// The components joined by '/'.
std::string joinPath(const std::vector<std::string>& components);

// The text of a host path as UTF-8, and a host path from UTF-8 text. Messages and names of this layer are UTF-8, and neither
// function throws: std::filesystem::path::string() converts to the system code page and throws on a name that page cannot hold.
std::string pathText(const std::filesystem::path& path);
std::filesystem::path pathFromText(std::string_view text);

}  // namespace kamata::assets
