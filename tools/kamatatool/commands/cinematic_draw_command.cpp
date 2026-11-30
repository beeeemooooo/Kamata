#include "commands/cinematic_draw_command.h"

#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "assets/cinematic_character.h"
#include "assets/cinematic_character_draw.h"
#include "assets/game_files.h"
#include "command.h"
#include "core/hash.h"
#include "core/png_writer.h"
#include "survey_options.h"

namespace kamata::tool {
namespace {

const char* functionName(assets::TextureFunction f) {
  switch (f) {
    case assets::TextureFunction::Modulate: return "modulate";
    case assets::TextureFunction::Decal: return "decal";
    case assets::TextureFunction::Highlight: return "highlight";
    case assets::TextureFunction::HighlightAlpha: return "highlight2";
  }
  return "?";
}

}  // namespace

int runCinematicDraw(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool cinematic-draw <disc: CHD or folder> [--out dir] [--expect key=value]...\n";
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
  const assets::ReleaseInfo& release = game.value->release();
  const auto pack = game.value->archive().readUnpacked(release.cinematic.characterEntry);
  if (!pack.ok()) { std::fprintf(stderr, "kamatatool: %s\n", pack.error.c_str()); return kExitError; }
  const auto character = assets::readCinematicCharacter(pack.value);
  if (!character.ok()) { std::fprintf(stderr, "kamatatool: %s\n", character.error.c_str()); return kExitError; }
  auto exe = assets::readWholeFile(game.value->files(), release.bootExecutable);
  if (!exe.ok()) { std::fprintf(stderr, "kamatatool: %s\n", exe.error.c_str()); return kExitError; }
  auto image = assets::ExecutableImage::parse(std::move(exe.value));
  if (!image.ok()) { std::fprintf(stderr, "kamatatool: %s\n", image.error.c_str()); return kExitError; }
  const auto draw = assets::readCinematicCharacterDraw(pack.value, character.value, image.value, release);
  if (!draw.ok()) {
    std::printf("character draw     REFUSED: %s\n", draw.error.c_str());
    return kExitDiffers;
  }
  const assets::CinematicCharacterDraw& d = draw.value;
  std::map<std::string, std::string> figures;
  std::uint64_t digest = core::kFnvOffset;
  if (!out.empty()) std::filesystem::create_directories(out);
  std::map<std::uint32_t, int> perChain;
  for (std::size_t i = 0; i < d.pictures.size(); ++i) {
    const assets::CharacterPicture& p = d.pictures[i];
    digest = core::fnv1a64(p.rgba.data(), p.rgba.size(), digest);
    const int n = perChain[p.chain]++;
    std::printf("texture %2zu  atlas of section %u  %ux%u  palette block %u\n", i, p.chain, p.width, p.height, p.paletteBlock);
    if (!out.empty()) {
      const core::Status written = core::writePng(std::filesystem::path(out) / ("chain" + std::to_string(p.chain) + "-" + std::to_string(n) + ".png"), p.width, p.height, p.rgba);
      if (!written.ok()) { std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str()); return kExitError; }
    }
  }
  std::vector<int> picturesUsed(d.pictures.size(), 0);
  std::uint64_t modeDigest = core::kFnvOffset;
  auto printPart = [&](const char* name, const assets::CharacterPartDraw& p) {
    std::printf("%-8s mode %u  %ux%u %s%s  picture %d%s%s\n", name, p.mode, p.width, p.height, functionName(p.function), p.hasAlphaChannel ? " +alpha" : "", p.picture, p.environment.present ? "  +reflection" : "",
                p.prelude.present ? "  +prelude" : "");
    if (p.picture >= 0) picturesUsed[static_cast<std::size_t>(p.picture)] += 1;
    const std::uint32_t row[4] = {p.mode, static_cast<std::uint32_t>(p.picture), p.width, p.height};
    modeDigest = core::fnv1a64(row, sizeof row, modeDigest);
  };
  for (std::size_t i = 0; i < d.parts.size(); ++i) printPart(("part " + std::to_string(i)).c_str(), d.parts[i]);
  printPart("shadow", d.shadowPart);
  for (std::uint32_t m = 0; m < assets::kCharacterDrawModes; ++m) {
    const assets::CharacterDrawMode& mode = assets::characterDrawMode(m);
    std::printf("mode %u  blend (%u - %u) * %u + %u const %u, alpha test %d f%u ref %u fail %u, dest-alpha test %d/%d, depth %d f%u write %d, FBA %d\n", m, static_cast<unsigned>(mode.blend.a), static_cast<unsigned>(mode.blend.b),
                static_cast<unsigned>(mode.blend.c), static_cast<unsigned>(mode.blend.d), mode.blend.constant, mode.alphaTest.enabled, static_cast<unsigned>(mode.alphaTest.function), mode.alphaTest.reference,
                static_cast<unsigned>(mode.alphaTest.onFail), mode.destinationAlpha.enabled, mode.destinationAlpha.mustBeSet, mode.depthTest, static_cast<unsigned>(mode.depthFunction), mode.depthWrite,
                mode.setDestinationAlpha);
  }
  long long used = 0;
  for (const int n : picturesUsed) used += n > 0 ? 1 : 0;
  figures["pictures"] = std::to_string(d.pictures.size());
  figures["pictures_used"] = std::to_string(used);
  figures["picture_digest"] = core::toHex16(digest);
  figures["part_digest"] = core::toHex16(modeDigest);
  std::printf("pictures           %zu (%lld used by the 44 parts and the shadow), picture digest %s, part digest %s\n", d.pictures.size(), used, core::toHex16(digest).c_str(), core::toHex16(modeDigest).c_str());
  return options.expectations.check([&](const std::string& key) {
    const auto it = figures.find(key);
    return it == figures.end() ? std::string() : it->second;
  }, kExitOk);
}

}  // namespace kamata::tool
