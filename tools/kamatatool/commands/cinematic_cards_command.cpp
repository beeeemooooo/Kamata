#include "commands/cinematic_cards_command.h"

#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "assets/cinematic_pictures.h"
#include "assets/game_files.h"
#include "command.h"
#include "core/hash.h"
#include "core/png_writer.h"
#include "survey_options.h"

namespace kamata::tool {
namespace {

std::string hex(std::uint32_t v) {
  char text[16];
  std::snprintf(text, sizeof text, "0x%X", v);
  return text;
}

}  // namespace

int runCinematicCards(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool cinematic-cards <disc: CHD or folder> [--out dir] [--expect key=value]...\n";
  std::string out;
  std::vector<std::string_view> rest;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--out" && i + 1 < args.size()) out = std::string(args[++i]);
    else rest.push_back(args[i]);
  }
  SurveyOptions options;
  if (!parseSurveyOptions(rest, usage, options)) return kExitError;
  auto game = assets::GameFiles::open(options.disc);
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  const auto pack = game.value->archive().readUnpacked(game.value->release().cinematic.characterEntry);
  if (!pack.ok()) { std::fprintf(stderr, "kamatatool: %s\n", pack.error.c_str()); return kExitError; }

  struct Set {
    std::string name;
    core::Outcome<assets::CinematicPictures> pictures;
  };
  std::vector<Set> sets;
  for (std::uint32_t card = 0; card < 5; ++card) sets.push_back({"card" + std::to_string(card), assets::readCinematicCard(pack.value, card)});
  sets.push_back({"banner", assets::readCinematicBanner(pack.value)});
  sets.push_back({"flare", assets::readCinematicFlare(pack.value)});

  std::map<std::string, std::string> figures;
  int status = kExitOk;
  std::uint64_t digest = core::kFnvOffset;
  long long total = 0;
  if (!out.empty()) std::filesystem::create_directories(out);
  for (const Set& set : sets) {
    if (!set.pictures.ok()) {
      std::printf("%-8s FAILED: %s\n", set.name.c_str(), set.pictures.error.c_str());
      status = kExitDiffers;
      continue;
    }
    const auto& pictures = set.pictures.value.pictures;
    figures[set.name + "_pictures"] = std::to_string(pictures.size());
    total += static_cast<long long>(pictures.size());
    std::string sizes;
    for (std::size_t i = 0; i < pictures.size(); ++i) {
      const assets::RunPicture& p = pictures[i];
      const std::vector<std::uint8_t> rgba = assets::toRgba8(p.texture);
      digest = core::fnv1a64(rgba.data(), rgba.size(), digest);
      sizes += (sizes.empty() ? "" : ",") + std::to_string(p.texture.width) + "x" + std::to_string(p.texture.height) + (p.texture.indexed ? "i" : "c");
      std::printf("%-8s picture %zu: %ux%u %s, block %s, palette block %s, corner (%u, %u)\n", set.name.c_str(), i, p.texture.width, p.texture.height, p.texture.indexed ? "indexed" : "colour", hex(p.block).c_str(),
                  hex(p.paletteBlock).c_str(), p.x, p.y);
      if (!out.empty()) {
        const core::Status written = core::writePng(std::filesystem::path(out) / (set.name + "-" + std::to_string(i) + ".png"), p.texture.width, p.texture.height, rgba);
        if (!written.ok()) { std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str()); return kExitError; }
      }
    }
    figures[set.name + "_sizes"] = sizes;
  }
  figures["pictures"] = std::to_string(total);
  figures["digest"] = core::toHex16(digest);
  std::printf("pictures           %lld, digest %s\n", total, core::toHex16(digest).c_str());
  return options.expectations.check([&](const std::string& key) {
    const auto it = figures.find(key);
    return it == figures.end() ? std::string() : it->second;
  }, status);
}

}  // namespace kamata::tool
