#pragma once
// The executable-backed kinds of a menu frame's tagged string words (`view::text_ref`), read from the user's executable: an address, a stack copy of an executable text (the low 30 bits name the text) and an
// inline literal (function and slot, `assets::readInlineLabel`). The runtime kind (a record of the frame's pool) is not the executable's: `render::menu::resolveMenuText` evaluates the pool and calls this for the
// words inside its records. The result is the production path of the builder's `MenuTextLookup` (the same signature, kept free of `render` here: `assets` links no render code). The image must outlive the function.
#include <cstdint>
#include <functional>
#include <string>

#include "assets/executable_image.h"

namespace kamata::assets {

// Empty for a word that names no text the executable holds (a stack address of a trace, an unreadable address, a label the function's code does not store).
std::function<std::string(std::uint32_t word)> menuExeTextLookup(const ExecutableImage& image);

}  // namespace kamata::assets
