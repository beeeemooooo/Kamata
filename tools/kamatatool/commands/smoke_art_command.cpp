#include "commands/smoke_art_command.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/texture/smoke_pictures.h"
#include "command.h"
#include "core/hash.h"
#include "core/png_writer.h"
#include "expectations.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage = "usage: kamatatool smoke-art <disc> [--out folder] [--expect key=value]...\n";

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

int runSmokeArt(std::span<const std::string_view> args) {
  Options options;
  if (!parse(args, options)) {
    std::fputs(kUsage, stderr);
    return kExitError;
  }
  auto game = assets::GameFiles::open(std::filesystem::path(options.disc));
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  const auto pictures = assets::loadSmokePictures(*game.value);
  if (!pictures.ok()) { std::fprintf(stderr, "kamatatool: %s\n", pictures.error.c_str()); return kExitError; }
  const std::pair<const char*, const assets::CpuTexture*> named[] = {{"mask", &pictures.value.mask}, {"layer1", &pictures.value.layerOne}, {"layer2", &pictures.value.layerTwo}};
  std::uint64_t digest = core::kFnvOffset, failures = 0;
  for (const auto& [name, texture] : named) {
    mixPicture(digest, *texture);
    std::size_t nonzero = 0;
    for (const std::uint8_t index : texture->indices) nonzero += index != 0;
    std::printf("%s: %u x %u, %zu texels not index 0, palette %08x %08x %08x %08x %08x\n", name, texture->width, texture->height, nonzero, texture->palette[0], texture->palette[1], texture->palette[2], texture->palette[3], texture->palette[15]);
    if (options.out.empty()) continue;
    std::filesystem::create_directories(options.out);
    const core::Status status = core::writePng(std::filesystem::path(options.out) / (std::string("smoke-") + name + ".png"), texture->width, texture->height, toRgba(*texture));
    if (!status.ok()) { std::fprintf(stderr, "kamatatool: %s\n", status.error.c_str()); ++failures; }
  }
  const auto figure = [&](const std::string& key) -> std::string {
    if (key == "pictures") return "3";
    if (key == "digest") return core::toHex16(digest);
    return {};
  };
  std::printf("pictures 3, digest %s\n", figure("digest").c_str());
  return options.expectations.check(figure, failures == 0 ? kExitOk : kExitError);
}

}  // namespace kamata::tool
