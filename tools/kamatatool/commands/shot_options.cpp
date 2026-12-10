#include "commands/shot_options.h"

#include <cstdlib>
#include <vector>

#include "core/hash.h"
#include "core/png_writer.h"
#include "host/picture_series.h"
#include "render/execute/readback.h"

namespace kamata::tool {
namespace {

bool parseNumber(const std::string& text, std::uint32_t& value) {
  char* end = nullptr;
  const unsigned long v = std::strtoul(text.c_str(), &end, 10);
  if (end == text.c_str() || *end != 0 || v > 100000) return false;
  value = static_cast<std::uint32_t>(v);
  return true;
}

bool parseSize(const std::string& text, std::uint32_t& width, std::uint32_t& height) {
  char* end = nullptr;
  const unsigned long w = std::strtoul(text.c_str(), &end, 10);
  if (end == text.c_str() || *end != 'x') return false;
  char* end2 = nullptr;
  const unsigned long h = std::strtoul(end + 1, &end2, 10);
  if (end2 == end + 1 || *end2 != 0 || w == 0 || h == 0 || w > 16384 || h > 16384) return false;
  width = static_cast<std::uint32_t>(w);
  height = static_cast<std::uint32_t>(h);
  return true;
}

}  // namespace

bool parseCount(std::string_view text, std::uint32_t least, std::uint32_t most, std::uint32_t& value) {
  const std::string owned(text);
  char* end = nullptr;
  const unsigned long v = std::strtoul(owned.c_str(), &end, 10);
  if (owned.empty() || end == owned.c_str() || *end != 0 || v < least || v > most) return false;
  value = static_cast<std::uint32_t>(v);
  return true;
}

bool parseRange(std::string_view text, std::uint32_t& first, std::uint32_t& last) {
  const std::size_t dash = text.find('-');
  std::uint32_t a = 0, b = 0;
  if (dash == std::string_view::npos || !parseCount(text.substr(0, dash), 0, 100000000, a) || !parseCount(text.substr(dash + 1), 0, 100000000, b) || a > b) return false;
  first = a;
  last = b;
  return true;
}

std::string seriesFile(const std::string& out, std::uint32_t n) { return host::shotRangePath(out, n); }

SceneOptionRead readSceneOption(std::span<const std::string_view> args, std::size_t& i, SceneChoice& choice) {
  const bool parts = args[i] == "--scene-parts";
  if (!parts && args[i] != "--scene-part-weight") return SceneOptionRead::NotOne;
  if (i + 1 >= args.size() || !parseCount(args[i + 1], parts ? 0 : 1, parts ? 8 : 100000, parts ? choice.parts : choice.minWeight)) return SceneOptionRead::Refused;
  ++i;
  return SceneOptionRead::Taken;
}

SceneOptionRead readCarSplit(std::span<const std::string_view> args, std::size_t& i, std::optional<bool>& carSplit) {
  if (args[i] != "--dev-car-split") return SceneOptionRead::NotOne;
  if (i + 1 >= args.size() || (args[i + 1] != "on" && args[i + 1] != "off")) return SceneOptionRead::Refused;
  carSplit = args[i + 1] == "on";
  ++i;
  return SceneOptionRead::Taken;
}

bool parseShotOptions(std::span<const std::string_view> args, ShotOptions& o, std::string_view fieldFlag) {
  bool haveField = false, haveFrom = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string a(args[i]);
    const bool hasValue = i + 1 < args.size();
    const std::string value = hasValue ? std::string(args[i + 1]) : std::string();
    if (a == "--no-debug") {
      o.debug = false;
    } else if (a == "--out" && hasValue) {
      o.out = value, ++i;
    } else if (a == "--adapter" && hasValue) {
      o.adapter = value, ++i;
    } else if (a == fieldFlag && hasValue) {
      if (!parseNumber(value, o.field)) return false;
      haveField = true, ++i;
    } else if (a == "--from" && hasValue) {
      if (!parseNumber(value, o.from)) return false;
      haveFrom = true, ++i;
    } else if (a == "--size" && hasValue) {
      if (!parseSize(value, o.width, o.height)) return false;
      ++i;
    } else if (o.disc.empty() && a.rfind("--", 0) != 0) {
      o.disc = a;
    } else {
      return false;
    }
  }
  if (!haveFrom) o.from = o.field;
  return !o.disc.empty() && !o.out.empty() && haveField && o.from <= o.field;
}

rhi::TextureDesc shotOutputDesc(const ShotOptions& options, const char* name) {
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA8Unorm;
  desc.w = options.width;
  desc.h = options.height;
  desc.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
  desc.name = name;
  return desc;
}

core::Outcome<std::uint64_t> writeShot(rhi::Device& gpu, rhi::Texture& output, const ShotOptions& options) {
  const std::vector<std::uint8_t> image = render::readTexture(gpu, output);
  if (auto written = core::writePng(options.out, options.width, options.height, image); !written.ok()) return core::Outcome<std::uint64_t>::failure(written.error);
  return core::Outcome<std::uint64_t>::success(core::fnv1a64(image.data(), image.size()));
}

}  // namespace kamata::tool
