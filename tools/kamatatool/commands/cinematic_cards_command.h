#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// cinematic-cards <disc> [--out dir] [--expect key=value]...: reads the cinematic's five cards (LHA-packed chains), the banner and the flare of the character pack (docs/formats/CINEMATIC.md 6), prints each one's pictures
// (size, kind, buffer block and corner) and a digest, and with --out writes every picture as an RGBA PNG. Exit 0, 1 an expectation differs or a section fails, 2 usage or file error.
int runCinematicCards(std::span<const std::string_view> args);

}  // namespace kamata::tool
