#include "commands/logo_art_command.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/geometry/geometry_hash.h"
#include "assets/logo_file.h"
#include "command.h"
#include "core/hash.h"
#include "core/png_writer.h"
#include "expectations.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage = "usage: kamatatool logo-art <disc> [--out folder] [--expect key=value]...\n";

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

// The wordmark as the game draws it once it has settled: each dot a red pixel (two lines of the 448), moved down by the game's drop.
std::vector<std::uint8_t> wordmarkImage(const assets::LogoFile& file, std::uint32_t width, std::uint32_t height) {
  std::vector<std::uint8_t> rgba(std::size_t{width} * height * 4, 0);
  for (std::size_t i = 3; i < rgba.size(); i += 4) rgba[i] = 255;
  for (const assets::LogoPoint& point : file.points) {
    const std::int32_t x = point.x / 16, line = (point.y + assets::kLogoPointDrop) / 16 * 2;
    for (std::int32_t row = line; row < line + 2; ++row) {
      if (x < 0 || row < 0 || x >= static_cast<std::int32_t>(width) || row >= static_cast<std::int32_t>(height)) continue;
      rgba[(std::size_t{static_cast<std::uint32_t>(row)} * width + static_cast<std::uint32_t>(x)) * 4] = point.intensity;
    }
  }
  return rgba;
}

// The model's triangles seen straight on (x to the right, y down as the game has it) at 32 pixels to a unit, filled white on black: the plate the strips make, for comparing with the frames.
constexpr float kModelScale = 32.0f, kModelLeft = -23.0f, kModelTop = -6.0f;
constexpr std::uint32_t kModelWidth = 1472, kModelHeight = 224;

std::vector<std::uint8_t> modelImage(const assets::LogoFile& file) {
  std::vector<std::uint8_t> rgba(std::size_t{kModelWidth} * kModelHeight * 4, 0);
  for (std::size_t i = 3; i < rgba.size(); i += 4) rgba[i] = 255;
  const auto toPixel = [](const float position[3], float& x, float& y) { x = (position[0] - kModelLeft) * kModelScale, y = (position[1] - kModelTop) * kModelScale; };
  for (const assets::geometry::CarPart& part : file.parts) {
    for (std::size_t t = 0; t + 2 < part.mesh.indices.size(); t += 3) {
      float x[3], y[3];
      for (std::size_t k = 0; k < 3; ++k) toPixel(part.mesh.vertices[part.mesh.indices[t + k]].position, x[k], y[k]);
      const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
      if (area == 0.0f) continue;
      const int x0 = static_cast<int>(std::floor(std::min({x[0], x[1], x[2]}))), x1 = static_cast<int>(std::ceil(std::max({x[0], x[1], x[2]})));
      const int y0 = static_cast<int>(std::floor(std::min({y[0], y[1], y[2]}))), y1 = static_cast<int>(std::ceil(std::max({y[0], y[1], y[2]})));
      for (int py = std::max(y0, 0); py <= std::min(y1, static_cast<int>(kModelHeight) - 1); ++py) {
        for (int px = std::max(x0, 0); px <= std::min(x1, static_cast<int>(kModelWidth) - 1); ++px) {
          const float cx = static_cast<float>(px) + 0.5f, cy = static_cast<float>(py) + 0.5f;
          const float w0 = ((x[1] - cx) * (y[2] - cy) - (x[2] - cx) * (y[1] - cy)) / area, w1 = ((x[2] - cx) * (y[0] - cy) - (x[0] - cx) * (y[2] - cy)) / area, w2 = 1.0f - w0 - w1;
          if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
          std::uint8_t* pixel = &rgba[(std::size_t{static_cast<std::uint32_t>(py)} * kModelWidth + static_cast<std::uint32_t>(px)) * 4];
          pixel[0] = pixel[1] = pixel[2] = 255;
        }
      }
    }
  }
  return rgba;
}

struct Figures {
  std::uint64_t points = 0;
  std::array<std::uint64_t, assets::kLogoPointGroups> groups{};
  std::uint64_t parts = 0, ranges = 0, vertices = 0, triangles = 0, images = 0, texturedRanges = 0;
  std::array<float, 3> lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};  // the model's positions
  std::array<float, 2> uvLo{1e30f, 1e30f}, uvHi{-1e30f, -1e30f};              // and its texture coordinates
  std::uint64_t digest = core::kFnvOffset;
};

Figures measure(const assets::LogoFile& file) {
  Figures f;
  f.points = file.points.size();
  for (const assets::LogoPoint& point : file.points) {
    ++f.groups[point.group];
    f.digest = core::fnv1a64(&point.intensity, sizeof point.intensity, f.digest);
    f.digest = core::fnv1a64(&point.x, sizeof point.x, f.digest);
    f.digest = core::fnv1a64(&point.y, sizeof point.y, f.digest);
  }
  f.parts = file.parts.size();
  for (const assets::geometry::CarPart& part : file.parts) {
    const assets::geometry::GeometryCounts counts = assets::geometry::countGeometry(part);
    f.ranges += counts.ranges, f.vertices += counts.vertices, f.triangles += counts.triangles;
    for (const assets::geometry::CarRange& range : part.mesh.ranges) f.texturedRanges += range.draw.material.primitive.textured;
    for (const assets::geometry::CarVertex& v : part.mesh.vertices) {
      for (std::size_t c = 0; c < 3; ++c) f.lo[c] = std::min(f.lo[c], v.position[c]), f.hi[c] = std::max(f.hi[c], v.position[c]);
      for (std::size_t c = 0; c < 2; ++c) f.uvLo[c] = std::min(f.uvLo[c], v.uv[c]), f.uvHi[c] = std::max(f.uvHi[c], v.uv[c]);
    }
    const std::uint64_t hash = assets::geometry::hashGeometry(part);
    f.digest = core::fnv1a64(&hash, sizeof hash, f.digest);
  }
  f.images = file.images.size();
  for (const assets::LogoImage& picture : file.images) {
    f.digest = core::fnv1a64(&picture.texture.width, sizeof picture.texture.width, f.digest);
    f.digest = core::fnv1a64(&picture.texture.height, sizeof picture.texture.height, f.digest);
    const std::vector<std::uint32_t> colours = assets::toColours(picture.texture);
    f.digest = core::fnv1a64(colours.data(), colours.size() * sizeof colours[0], f.digest);
  }
  return f;
}

std::string figureOf(const Figures& f, const std::string& key) {
  if (key == "points") return std::to_string(f.points);
  for (std::size_t g = 0; g < f.groups.size(); ++g) {
    if (key == "group_" + std::to_string(g)) return std::to_string(f.groups[g]);
  }
  if (key == "parts") return std::to_string(f.parts);
  if (key == "ranges") return std::to_string(f.ranges);
  if (key == "textured_ranges") return std::to_string(f.texturedRanges);
  if (key == "vertices") return std::to_string(f.vertices);
  if (key == "triangles") return std::to_string(f.triangles);
  if (key == "images") return std::to_string(f.images);
  if (key == "digest") return core::toHex16(f.digest);
  return {};
}

}  // namespace

int runLogoArt(std::span<const std::string_view> args) {
  Options options;
  if (!parse(args, options)) {
    std::fputs(kUsage, stderr);
    return kExitError;
  }
  auto game = assets::GameFiles::open(std::filesystem::path(options.disc));
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  const auto logo = assets::loadLogoFile(*game.value);
  if (!logo.ok()) { std::fprintf(stderr, "kamatatool: %s\n", logo.error.c_str()); return kExitError; }
  const assets::LogoFile& file = logo.value;
  const Figures f = measure(file);
  std::printf("points      %llu (groups", static_cast<unsigned long long>(f.points));
  for (const std::uint64_t g : f.groups) std::printf(" %llu", static_cast<unsigned long long>(g));
  std::printf(")\n");
  std::printf("model       %llu parts, %llu draw ranges (%llu textured), %llu vertices, %llu triangles\n", static_cast<unsigned long long>(f.parts), static_cast<unsigned long long>(f.ranges), static_cast<unsigned long long>(f.texturedRanges),
              static_cast<unsigned long long>(f.vertices), static_cast<unsigned long long>(f.triangles));
  std::printf("extent      x %g to %g, y %g to %g, z %g to %g; texture coordinates u %g to %g, v %g to %g\n", f.lo[0], f.hi[0], f.lo[1], f.hi[1], f.lo[2], f.hi[2], f.uvLo[0], f.uvHi[0], f.uvLo[1], f.uvHi[1]);
  for (const assets::LogoImage& image : file.images) {
    std::printf("image       chain %u at (%u, %u), %u x %u, %s\n", image.chain, image.x, image.y, image.texture.width, image.texture.height, image.texture.indexed ? "indexed" : "colour");
  }
  std::printf("digest      %s\n", core::toHex16(f.digest).c_str());
  std::uint64_t failures = 0;
  if (!options.out.empty()) {
    std::filesystem::create_directories(options.out);
    const auto write = [&](const std::string& name, std::uint32_t width, std::uint32_t height, const std::vector<std::uint8_t>& rgba) {
      const core::Status status = core::writePng(std::filesystem::path(options.out) / name, width, height, rgba);
      if (!status.ok()) { std::fprintf(stderr, "kamatatool: %s\n", status.error.c_str()); ++failures; }
    };
    write("logo-wordmark.png", 640, 448, wordmarkImage(file, 640, 448));
    write("logo-model.png", kModelWidth, kModelHeight, modelImage(file));
    for (std::size_t i = 0; i < file.images.size(); ++i) write("logo-image-" + std::to_string(i) + ".png", file.images[i].texture.width, file.images[i].texture.height, assets::toRgba8(file.images[i].texture));
  }
  return options.expectations.check([&](const std::string& key) { return figureOf(f, key); }, failures == 0 ? kExitOk : kExitError);
}

}  // namespace kamata::tool
