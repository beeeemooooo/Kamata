#include "commands/hud_art_command.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/hud/hud_art_build.h"
#include "assets/hud/hud_files.h"
#include "assets/hud/hud_sheets.h"
#include "assets/hud/needle_file.h"
#include "command.h"
#include "core/hash.h"
#include "expectations.h"
#include "core/png_writer.h"

namespace kamata::tool {
namespace {

constexpr std::uint32_t kCensusCourse = 0;   // the course whose map the art census builds (its digest depends on it)
constexpr const char* kUsage = "usage: kamatatool hud-art <disc> [--kind N] [--out folder [--raw]] [--expect key=value]...\n";

struct Options {
  std::string disc;
  int kind = -1;  // -1: every kind
  std::string out;
  bool raw = false;   // the sheets as the palettes have them, alpha included, not laid over a grey
  Expectations expectations;
};

bool parseKind(std::string_view text, int& kind) {
  const auto parsed = std::from_chars(text.data(), text.data() + text.size(), kind);
  return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() && assets::isHudKind(kind);
}

bool parse(std::span<const std::string_view> args, Options& options) {
  if (args.empty()) return false;
  options.disc = std::string(args[0]);
  for (std::size_t i = 1; i < args.size(); ++i) {
    if (args[i] == "--kind" && i + 1 < args.size()) {
      if (!parseKind(args[++i], options.kind)) return false;
    } else if (args[i] == "--out" && i + 1 < args.size()) {
      options.out = std::string(args[++i]);
    } else if (args[i] == "--raw") {
      options.raw = true;
    } else if (args[i] == "--expect" && i + 1 < args.size()) {
      if (!options.expectations.add(args[++i])) return false;
    } else {
      return false;
    }
  }
  return true;
}

// The colours of a texture as RGBA8. For looking at (`raw` false) the game's alpha (kGameOpaqueAlpha is opaque) lays the colour over a grey, so a transparent texel is the grey and the picture is opaque;
// `raw` keeps the texels as the palette has them, the alpha in the game's own scale (0 to 128), for reading a palette's alpha.
std::vector<std::uint8_t> toRgba(const assets::CpuTexture& texture, bool raw) {
  const std::vector<std::uint32_t> colours = assets::toColours(texture);
  constexpr std::uint32_t kGrey = 96, kOpaque = assets::kGameOpaqueAlpha;
  std::vector<std::uint8_t> out;
  out.reserve(colours.size() * 4);
  for (const std::uint32_t c : colours) {
    if (raw) {
      out.insert(out.end(), {static_cast<std::uint8_t>(c & 0xFF), static_cast<std::uint8_t>((c >> 8) & 0xFF), static_cast<std::uint8_t>((c >> 16) & 0xFF), static_cast<std::uint8_t>((c >> 24) & 0xFF)});
      continue;
    }
    const std::uint32_t alpha = std::min<std::uint32_t>(kOpaque, (c >> 24) & 0xFF);
    const auto mix = [alpha](std::uint32_t value) { return static_cast<std::uint8_t>((value * alpha + kGrey * (kOpaque - alpha)) / kOpaque); };
    out.insert(out.end(), {mix(c & 0xFF), mix((c >> 8) & 0xFF), mix((c >> 16) & 0xFF), 255});
  }
  return out;
}

// Whether the first cell of `sprite` reads the same in both fills of the memory: every texel of the cell was written by the files. Its hash goes to `hash`.
// Only indexed sheets are judged (every sheet the table names is).
bool cellWritten(const assets::CpuTexture& a, const assets::CpuTexture& b, const assets::HudSprite& sprite, std::uint64_t& hash) {
  if (!a.indexed || !b.indexed || a.width != b.width || a.height != b.height || a.palette != b.palette) return false;
  std::uint64_t cell = core::kFnvOffset;
  for (std::int32_t y = sprite.v; y < sprite.v + sprite.height; ++y) {
    for (std::int32_t x = sprite.u; x < sprite.u + sprite.width; ++x) {
      if (x < 0 || y < 0 || x >= static_cast<std::int32_t>(a.width) || y >= static_cast<std::int32_t>(a.height)) return false;
      const std::size_t at = static_cast<std::size_t>(y) * a.width + static_cast<std::size_t>(x);
      if (a.indices[at] != b.indices[at]) return false;
      cell = core::fnv1a64(&a.indices[at], 1, cell);
    }
  }
  hash = core::fnv1a64(a.palette.data(), a.palette.size() * sizeof(a.palette[0]), cell);
  return true;
}

struct Totals {
  std::uint64_t kinds = 0, kindsWithoutFiles = 0, kindsNotComposed = 0, spritesWritten = 0, spritesUnwritten = 0, pngFailures = 0;
  std::uint64_t digest = core::kFnvOffset;
  std::uint64_t needleKinds = 0, needleFiles = 0, needleFailures = 0, needleStrips = 0, needleVertices = 0;  // kinds whose needle file was read, distinct files, failures, what the files hold
  std::uint64_t artSheets = 0, artSprites = 0, artFailures = 0;   // the art of kind 0: its sheets, the sprites that are on one, builds that failed
  std::uint64_t artDigest = core::kFnvOffset;                      // of its sheets (size and texels) and the sprite-to-sheet map
  std::set<std::uint32_t> needleEntries;                                                                    // the archive entries already counted
  std::uint64_t needleDigest = core::kFnvOffset;                                            // of every needle file and the hub of its kind (a digest of its own: `digest` is the sprites')
};

unsigned long long wide(std::uint64_t value) { return static_cast<unsigned long long>(value); }

constexpr std::size_t kFamilies = 3;  // the tachometer file's memory, the panel files', the common file's
constexpr const char* kFamilyNames[kFamilies] = {"tach", "panel", "common"};

// The common file's race sheet, shared by every kind: composed once into each fill.
struct CommonSheets {
  assets::gs::ImageMemory zeros{0x00}, ones{0xFF};
};

// What the files of a kind wrote for one sprite: which family's memory holds its first cell (0 the tachometer's, 1 the panels', 2 the common file's), the cell's hash and the sheet.
struct Placement {
  bool written = false;
  std::uint32_t family = 0;
  std::uint64_t hash = 0;
  assets::CpuTexture sheet;
};

Placement placeSprite(const assets::HudSheets& zeros, const assets::HudSheets& ones, const CommonSheets& common, const assets::HudSprite& sprite) {
  const assets::gs::ImageMemory* const fromZeros[kFamilies] = {&zeros.tachometer, &zeros.panels, &common.zeros};
  const assets::gs::ImageMemory* const fromOnes[kFamilies] = {&ones.tachometer, &ones.panels, &common.ones};
  for (std::uint32_t family = 0; family < kFamilies; ++family) {
    auto a = assets::readHudTexture(*fromZeros[family], sprite.texture);
    const auto b = assets::readHudTexture(*fromOnes[family], sprite.texture);
    Placement placement;
    if (a.ok() && b.ok() && cellWritten(a.value, b.value, sprite, placement.hash)) {
      placement.written = true;
      placement.family = family;
      placement.sheet = std::move(a.value);
      return placement;
    }
  }
  return {};
}

void mixInto(Totals& totals, int kind, std::size_t index, const Placement& placement) {
  const std::uint32_t spriteIndex = static_cast<std::uint32_t>(index);
  totals.digest = core::fnv1a64(&kind, sizeof kind, totals.digest);
  totals.digest = core::fnv1a64(&spriteIndex, sizeof spriteIndex, totals.digest);
  totals.digest = core::fnv1a64(&placement.family, sizeof placement.family, totals.digest);
  totals.digest = core::fnv1a64(&placement.hash, sizeof placement.hash, totals.digest);
}

void writeSheet(const std::string& folder, int kind, const assets::HudSprite& sprite, const Placement& placement, bool raw, Totals& totals) {
  std::filesystem::create_directories(folder);
  char name[64];
  std::snprintf(name, sizeof name, "k%d-%s-%016llx.png", kind, kFamilyNames[placement.family], wide(sprite.texture));
  const core::Status status = core::writePng(std::filesystem::path(folder) / name, placement.sheet.width, placement.sheet.height, toRgba(placement.sheet, raw));
  if (!status.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", status.error.c_str());
    ++totals.pngFailures;
  }
}

template <typename T>
void mixValue(std::uint64_t& digest, const T& value) {
  digest = core::fnv1a64(&value, sizeof value, digest);
}

// The pointer of a kind with a needle file: the file read and checked, and its hub from the executable. Kinds share files (kinds 0 to 5 read four), so the file's own figures
// (strips, vertices) are counted once per archive entry; the digest takes the kind, its rule and hub every time and a file's strips the first time.
void countNeedle(assets::GameFiles& game, const assets::ExecutableImage& image, const assets::HudFiles& files, Totals& totals) {
  auto bytes = game.archive().readUnpacked(files.firstEntry);
  const auto hub = assets::readHudNeedleHub(image, game.release().hud, files);
  if (!bytes.ok() || !hub.ok()) {
    ++totals.needleFailures;
    std::printf("kind %d: needle file %u: %s\n", files.kind, files.firstEntry, (bytes.ok() ? hub.error : bytes.error).c_str());
    return;
  }
  const auto needle = assets::readHudNeedleFile(bytes.value);
  if (!needle.ok()) {
    ++totals.needleFailures;
    std::printf("kind %d: needle file %u: %s\n", files.kind, files.firstEntry, needle.error.c_str());
    return;
  }
  ++totals.needleKinds;
  std::uint64_t& digest = totals.needleDigest;
  const assets::HudNeedleRule& rule = needle.value.rule;
  mixValue(digest, files.kind);
  mixValue(digest, rule.low);
  mixValue(digest, rule.high);
  mixValue(digest, rule.slopeBelow);
  mixValue(digest, rule.slopeMiddle);
  mixValue(digest, rule.slopeAbove);
  mixValue(digest, hub.value.x);
  mixValue(digest, hub.value.y);
  mixValue(digest, hub.value.scale);
  if (!totals.needleEntries.insert(files.firstEntry).second) return;
  ++totals.needleFiles;
  for (const assets::HudNeedleStrip& strip : needle.value.strips) {
    ++totals.needleStrips;
    const std::uint32_t count = static_cast<std::uint32_t>(strip.vertices.size());
    mixValue(digest, count);
    for (const assets::HudNeedleVertex& v : strip.vertices) {
      ++totals.needleVertices;
      digest = core::fnv1a64(&v, sizeof v, digest);
    }
  }
}

// One kind: its files composed into two fills, every sprite placed. A kind with no files, or whose files do not play, is counted and named.
void countKind(assets::GameFiles& game, const assets::ExecutableImage& image, const std::vector<assets::HudSprite>& sprites, const CommonSheets& common, int kind, const Options& options, Totals& totals) {
  ++totals.kinds;
  const auto files = assets::hudFilesOfKind(image, game.release().hud, kind);
  if (!files.ok()) {
    ++totals.kindsWithoutFiles;
    std::printf("kind %d: %s\n", kind, files.error.c_str());
    return;
  }
  if (files.value.firstIsNeedleFile()) countNeedle(game, image, files.value, totals);
  assets::HudSheets zeros(0x00), ones(0xFF);
  const core::Status a = assets::composeHudSheets(game.archive(), files.value, zeros, assets::HudLight::Unlit);
  const core::Status b = assets::composeHudSheets(game.archive(), files.value, ones, assets::HudLight::Unlit);
  if (!a.ok() || !b.ok()) {
    ++totals.kindsNotComposed;
    std::printf("kind %d: %s\n", kind, (a.ok() ? b.error : a.error).c_str());
    return;
  }
  std::map<std::uint64_t, bool> sheetsWritten;  // the sheets already written as PNGs
  std::uint64_t kindWritten = 0, kindUnwritten = 0;
  for (std::size_t i = 0; i < sprites.size(); ++i) {
    const Placement placement = placeSprite(zeros, ones, common, sprites[i]);
    if (!placement.written) {
      ++kindUnwritten;
      continue;
    }
    ++kindWritten;
    mixInto(totals, kind, i, placement);
    if (!options.out.empty() && sheetsWritten.emplace(sprites[i].texture ^ (std::uint64_t{placement.family} << 63), true).second) writeSheet(options.out, kind, sprites[i], placement, options.raw, totals);
  }
  totals.spritesWritten += kindWritten;
  totals.spritesUnwritten += kindUnwritten;
  std::printf("kind %d: %s file %u, panels %u and %u: %llu sprites written, %llu not\n", kind, files.value.firstIsNeedleFile() ? "needle" : "tachometer", files.value.firstEntry,
              files.value.panelEntries[0], files.value.panelEntries[1], wide(kindWritten), wide(kindUnwritten));
}

}  // namespace

int runHudArt(std::span<const std::string_view> args) {
  Options options;
  if (!parse(args, options)) {
    std::fprintf(stderr, "%s", kUsage);
    return kExitError;
  }
  auto game = assets::GameFiles::open(std::filesystem::path(options.disc));
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) { std::fprintf(stderr, "kamatatool: %s\n", bytes.error.c_str()); return kExitError; }
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) { std::fprintf(stderr, "kamatatool: %s\n", image.error.c_str()); return kExitError; }
  const auto sprites = assets::readHudSprites(image.value, game.value->release().hud);
  if (!sprites.ok()) { std::fprintf(stderr, "kamatatool: %s\n", sprites.error.c_str()); return kExitError; }

  CommonSheets common;
  for (assets::gs::ImageMemory* memory : {&common.zeros, &common.ones}) {
    const core::Status composed = assets::composeHudCommonSheet(game.value->archive(), game.value->release().hud, *memory);
    if (!composed.ok()) { std::fprintf(stderr, "kamatatool: %s\n", composed.error.c_str()); return kExitError; }
  }
  Totals totals;
  const int first = options.kind < 0 ? 0 : options.kind;
  const int last = options.kind < 0 ? assets::kLargestHudKind : options.kind;
  for (int kind = first; kind <= last; ++kind) countKind(*game.value, image.value, sprites.value, common, kind, options, totals);

  if (first == 0) {
    auto art = assets::buildHudArt(*game.value, image.value, 0, kCensusCourse, 0);
    if (!art.ok()) {
      ++totals.artFailures;
      std::printf("art of kind 0: %s\n", art.error.c_str());
    } else {
      totals.artSheets = art.value.sheets.size();
      for (const assets::HudSheet& sheet : art.value.sheets) {
        mixValue(totals.artDigest, sheet.width);
        mixValue(totals.artDigest, sheet.height);
        totals.artDigest = core::fnv1a64(sheet.rgba.data(), sheet.rgba.size(), totals.artDigest);
      }
      for (const assets::HudArtSprite& sprite : art.value.sprites) {
        mixValue(totals.artDigest, sprite.sheet);
        mixValue(totals.artDigest, sprite.litSheet);
        totals.artSprites += sprite.sheet >= 0 ? 1 : 0;
      }
    }
  }

  const auto figure = [&](const std::string& key) -> std::string {
    if (key == "kinds") return std::to_string(totals.kinds);
    if (key == "kinds_without_files") return std::to_string(totals.kindsWithoutFiles);
    if (key == "kinds_not_composed") return std::to_string(totals.kindsNotComposed);
    if (key == "sprites_written") return std::to_string(totals.spritesWritten);
    if (key == "sprites_unwritten") return std::to_string(totals.spritesUnwritten);
    if (key == "digest") return core::toHex16(totals.digest);
    if (key == "art_sheets") return std::to_string(totals.artSheets);
    if (key == "art_sprites") return std::to_string(totals.artSprites);
    if (key == "art_failures") return std::to_string(totals.artFailures);
    if (key == "art_digest") return core::toHex16(totals.artDigest);
    if (key == "needle_kinds") return std::to_string(totals.needleKinds);
    if (key == "needle_files") return std::to_string(totals.needleFiles);
    if (key == "needle_failures") return std::to_string(totals.needleFailures);
    if (key == "needle_strips") return std::to_string(totals.needleStrips);
    if (key == "needle_vertices") return std::to_string(totals.needleVertices);
    if (key == "needle_digest") return core::toHex16(totals.needleDigest);
    return {};
  };
  std::printf("kinds %s, without files %s, not composed %s, sprites written %s, unwritten %s, digest %s\n", figure("kinds").c_str(), figure("kinds_without_files").c_str(),
              figure("kinds_not_composed").c_str(), figure("sprites_written").c_str(), figure("sprites_unwritten").c_str(), figure("digest").c_str());
  std::printf("needle: kinds %s, distinct files %s (failed %s), strips %s, vertices %s, digest %s\n", figure("needle_kinds").c_str(), figure("needle_files").c_str(), figure("needle_failures").c_str(), figure("needle_strips").c_str(), figure("needle_vertices").c_str(),
              figure("needle_digest").c_str());
  if (first == 0) std::printf("art of kind 0: sheets %s, sprites on a sheet %s (failed %s), digest %s\n", figure("art_sheets").c_str(), figure("art_sprites").c_str(), figure("art_failures").c_str(), figure("art_digest").c_str());
  return options.expectations.check(figure, totals.pngFailures == 0 && totals.needleFailures == 0 && totals.artFailures == 0 ? kExitOk : kExitError);
}

}  // namespace kamata::tool
