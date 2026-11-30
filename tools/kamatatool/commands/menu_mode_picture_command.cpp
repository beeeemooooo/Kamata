#include "commands/menu_mode_picture_command.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/menu/menu_mode_picture.h"
#include "command.h"
#include "core/png_writer.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage = "usage: kamatatool menu-mode-picture <disc> --item N --frame F --out file.png [--raw] [--swap]\n  --raw: alpha 255 everywhere; --swap: red and green exchanged, as the race mode list does (0x274528)\n";

}  // namespace

int runMenuModePicture(std::span<const std::string_view> args) {
  if (args.empty()) {
    std::fputs(kUsage, stderr);
    return kExitError;
  }
  const std::string disc(args[0]);
  std::string out;
  std::uint32_t item = 0, frame = 0;
  bool raw = false, swap = false;
  for (std::size_t i = 1; i < args.size(); ++i) {
    if (args[i] == "--item" && i + 1 < args.size()) item = static_cast<std::uint32_t>(std::strtoul(std::string(args[++i]).c_str(), nullptr, 0));
    else if (args[i] == "--frame" && i + 1 < args.size()) frame = static_cast<std::uint32_t>(std::strtoul(std::string(args[++i]).c_str(), nullptr, 0));
    else if (args[i] == "--out" && i + 1 < args.size()) out = std::string(args[++i]);
    else if (args[i] == "--raw") raw = true;
    else if (args[i] == "--swap") swap = true;
    else {
      std::fputs(kUsage, stderr);
      return kExitError;
    }
  }
  if (out.empty()) {
    std::fputs(kUsage, stderr);
    return kExitError;
  }
  auto game = assets::GameFiles::open(std::filesystem::path(disc));
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  const auto pack = game.value->archive().readUnpacked(game.value->release().menu.fontMeshEntry);
  if (!pack.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", pack.error.c_str());
    return kExitError;
  }
  const auto picture = assets::decodeModePicture(pack.value, item, frame);
  if (!picture.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", picture.error.c_str());
    return kExitError;
  }
  // The sheet the host draws (the palette read through the chip's slot order, alpha 0x80 opaque); `--swap` is the race mode list's red and green exchange (`0x274528`).
  std::vector<std::uint8_t> rgba = assets::modePictureSheet(picture.value, swap).rgba;
  if (raw) {
    for (std::size_t p = 3; p < rgba.size(); p += 4) rgba[p] = 255;
  }
  if (const core::Status s = core::writePng(out, assets::kModePictureWidth, assets::kModePictureHeight, rgba); !s.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", s.error.c_str());
    return kExitError;
  }
  std::printf("item %u frame %u: %s\n", item, frame, out.c_str());
  return kExitOk;
}

}  // namespace kamata::tool
