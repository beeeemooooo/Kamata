#include "commands/reflection_art_command.h"

#include <cstdio>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/texture/reflection_sources.h"
#include "command.h"
#include "core/hash.h"
#include "core/png_writer.h"
#include "load/reflection_data_load.h"
#include "expectations.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage = "usage: kamatatool reflection-art <disc> [--out folder] [--expect key=value]...\n";

struct Options {
  std::string disc;
  std::string out;
  Expectations expectations;
};

bool parse(std::span<const std::string_view> args, Options& options) {
  if (args.empty()) return false;
  options.disc = std::string(args[0]);
  for (std::size_t i = 1; i < args.size(); ++i) {
    if (args[i] == "--out" && i + 1 < args.size()) {
      options.out = std::string(args[++i]);
    } else if (args[i] == "--expect" && i + 1 < args.size()) {
      if (!options.expectations.add(args[++i])) return false;
    } else {
      return false;
    }
  }
  return true;
}

std::vector<std::uint8_t> toRgba(const assets::CpuTexture& texture) {
  std::vector<std::uint8_t> out;
  for (const std::uint32_t word : assets::toColours(texture)) {
    const std::uint32_t c = assets::expandGameColour(word);
    out.insert(out.end(), {static_cast<std::uint8_t>(c), static_cast<std::uint8_t>(c >> 8), static_cast<std::uint8_t>(c >> 16), static_cast<std::uint8_t>(c >> 24)});
  }
  return out;
}

void mixPicture(std::uint64_t& digest, const assets::CpuTexture& texture) {
  digest = core::fnv1a64(&texture.width, sizeof texture.width, digest);
  digest = core::fnv1a64(&texture.height, sizeof texture.height, digest);
  const std::vector<std::uint32_t> colours = assets::toColours(texture);
  digest = core::fnv1a64(colours.data(), colours.size() * sizeof colours[0], digest);
}

}  // namespace

int runReflectionArt(std::span<const std::string_view> args) {
  Options options;
  if (!parse(args, options)) {
    std::fputs(kUsage, stderr);
    return kExitError;
  }
  auto game = assets::GameFiles::open(std::filesystem::path(options.disc));
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  const assets::ReleaseInfo& release = game.value->release();
  auto bytes = assets::readWholeFile(game.value->files(), release.bootExecutable);
  if (!bytes.ok()) { std::fprintf(stderr, "kamatatool: %s\n", bytes.error.c_str()); return kExitError; }
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) { std::fprintf(stderr, "kamatatool: %s\n", image.error.c_str()); return kExitError; }

  // The game's tables of reflection modes: a group whose table has a mode 3 row needs a file with mode 3's picture (D2004: the odd entries belong only to groups with none; refused otherwise).
  const auto modes = load::loadReflectionData(image.value, release.reflection);
  if (!modes.ok()) { std::fprintf(stderr, "kamatatool: %s\n", modes.error.c_str()); return kExitError; }
  std::uint64_t keys = 0, failures = 0, withThree = 0, digest = core::kFnvOffset, digestThree = core::kFnvOffset;
  std::set<std::uint32_t> entries;
  for (const std::uint16_t courseEntry : release.geometry.courseEntries) {
    const std::uint32_t key = courseEntry - release.entries.courseFileFirst;
    ++keys;
    const auto entry = assets::reflectionEntryOf(release, image.value, key);
    const auto pictures = assets::loadReflectionSources(*game.value, image.value, key);
    if (!pictures.ok()) {
      ++failures;
      std::printf("key %u: %s\n", key, pictures.error.c_str());
      continue;
    }
    std::printf("key %2u: entry %u%s\n", key, entry.value, pictures.value.hasModeThree ? "" : " (no mode 3 picture)");
    if (const core::Status fits = load::checkModeThreePicture(modes.value, key / release.entries.coursesPerGroup, pictures.value.hasModeThree); !fits.ok()) {
      ++failures;
      std::printf("key %u: %s\n", key, fits.error.c_str());
    }
    mixPicture(digest, pictures.value.sky);
    mixPicture(digest, pictures.value.strips[1]);
    mixPicture(digest, pictures.value.strips[2]);
    mixPicture(digestThree, pictures.value.strips[3]);   // (mode 3's pictures have a digest of their own: the one above is the stored one of docs/formats/ENV_MAP.md 2)
    if (pictures.value.hasModeThree) ++withThree;
    if (!entries.insert(entry.value).second || options.out.empty()) continue;
    std::filesystem::create_directories(options.out);
    const std::pair<const char*, const assets::CpuTexture*> named[] = {{"sky", &pictures.value.sky}, {"mode1", &pictures.value.strips[1]}, {"mode2", &pictures.value.strips[2]}, {"mode3", &pictures.value.strips[3]}};   // (the digest above keeps its three pictures: it is the stored one of docs/formats/ENV_MAP.md 2)
    for (const auto& [name, texture] : named) {
      const std::string file_name = "e" + std::to_string(entry.value) + "-" + name + ".png";
      const core::Status status = core::writePng(std::filesystem::path(options.out) / file_name, texture->width, texture->height, toRgba(*texture));
      if (!status.ok()) { std::fprintf(stderr, "kamatatool: %s\n", status.error.c_str()); ++failures; }
    }
  }
  const auto figure = [&](const std::string& key) -> std::string {
    if (key == "keys") return std::to_string(keys);
    if (key == "entries") return std::to_string(entries.size());
    if (key == "failures") return std::to_string(failures);
    if (key == "digest") return core::toHex16(digest);
    if (key == "digest3") return core::toHex16(digestThree);
    if (key == "mode3keys") return std::to_string(withThree);
    return {};
  };
  std::printf("keys %s, distinct entries %s, failures %s, digest %s, mode 3 pictures in %s keys, digest of them %s\n", figure("keys").c_str(), figure("entries").c_str(), figure("failures").c_str(), figure("digest").c_str(),
              figure("mode3keys").c_str(), figure("digest3").c_str());
  return options.expectations.check(figure, failures == 0 ? kExitOk : kExitError);
}

}  // namespace kamata::tool
