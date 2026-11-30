#include "commands/course_assets_survey_command.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <cstdio>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/geometry/course_geometry.h"
#include "assets/geometry/course_props.h"
#include "assets/geometry/course_redraw_texture.h"
#include "assets/geometry/course_texture_coverage.h"
#include "assets/geometry/course_texture_requests.h"
#include "assets/geometry/course_visibility.h"
#include "assets/geometry/release_geometry.h"
#include "assets/texture/car_cache.h"
#include "assets/texture/course_texture_reader.h"
#include "assets/texture/course_textures.h"
#include "assets/texture/indexed_readback.h"
#include "assets/texture/texture_digest.h"
#include "assets/texture/texture_rect.h"
#include "command.h"
#include "core/hash.h"
#include "core/value_hash.h"
#include "survey_options.h"

namespace kamata::tool {
namespace {

namespace geo = assets::geometry;
using assets::CourseTexture;
using assets::CpuTexture;
using geo::TextureKey;
using geo::TextureUse;

// What reading the textures of one set of draws (a course's, or its props') found. Counts of keys are of distinct TextureKeys.
struct TextureCheck {
  std::size_t keys = 0;
  std::size_t mipmapped = 0;        // keys read with mip levels
  std::size_t unwrittenKeys = 0;    // keys with a sampled texel (of any level) or a palette entry that the two fills read differently
  std::size_t unwrittenTexels = 0;  // the sampled texels of all levels that differ between the fills
  std::size_t sampledTexels = 0;    // the sampled texels of all levels
  std::size_t overCarCache = 0;     // keys whose texels or palette lie in the car cache's blocks
  std::size_t paletteOffsets = 0;   // keys with a palette offset other than 0
  std::map<unsigned, std::size_t> bufferWidths;
  std::uint64_t digest = core::kFnvOffset;
  std::vector<std::string> details;  // the first keys with unwritten texels
};

struct CourseRow {
  std::uint16_t entry = 0;
  bool read = false;  // the chain composed and every key was read
  TextureCheck course, props;
  std::size_t propsParts = 0, propsFrameChains = 0, propsDrawsWithoutPicture = 0;
  std::size_t propsUnwrittenWithoutFrames = 0;  // props keys with a sampled texel or palette entry no chain wrote when only the course chain is played
  bool redrawUnwritten = false;    // the redraw texture, whole, reads differently on the two fills
  std::size_t changedByProps = 0;  // course keys whose texture differs when the props' chains are played after the course's
  // docs/status/k8/memory.md P1: the race's keys (the course's and the props' textures as the race reads them) whose expansion has a translucent texel, and the keys on which reading it from the indices
  // and the palette (`assets::hasTranslucentTexel`, what the scene now classifies a cut texture's materials by) disagrees with the expansion (0: the classification is the same).
  std::size_t raceKeys = 0, translucentKeys = 0, translucentDisagree = 0;
  std::size_t visibilityLists = 0, visibilityBlocks = 0;
  std::uint64_t visibilityDigest = 0;
  std::vector<std::string> problems;
};

// Whether level `level` texel (x, y) is sampled: some texel of the level-0 block it covers is.
bool levelTexelSampled(const TextureUse& use, unsigned level, std::uint32_t x, std::uint32_t y) {
  const std::uint32_t size = 1u << level;
  for (std::uint32_t v = y * size; v < std::min(use.height, (y + 1) * size); ++v) {
    for (std::uint32_t u = x * size; u < std::min(use.width, (x + 1) * size); ++u) {
      if (use.samples(u, v)) return true;
    }
  }
  return false;
}

bool samePalette(const CpuTexture& a, const CpuTexture& b) { return std::equal(a.palette.begin(), a.palette.begin() + 16, b.palette.begin()); }

// Compares what the two fills read in the texels some draw samples (every level) and in the palette. Adds to the check's counts.
void compareFills(const TextureKey& key, const TextureUse& use, const CourseTexture& zero, const CourseTexture& full, TextureCheck& check) {
  std::size_t differing = 0, sampled = 0;
  std::string perLevel;  // the unwritten texels of each level, for the details
  for (std::size_t level = 0; level < zero.levels.size(); ++level) {
    const CpuTexture& a = zero.levels[level];
    const CpuTexture& b = full.levels[level];
    const std::size_t before = differing;
    for (std::uint32_t y = 0; y < a.height; ++y) {
      for (std::uint32_t x = 0; x < a.width; ++x) {
        if (!levelTexelSampled(use, static_cast<unsigned>(level), x, y)) continue;
        ++sampled;
        differing += a.indices[std::size_t{y} * a.width + x] != b.indices[std::size_t{y} * b.width + x];
      }
    }
    perLevel += (level ? "," : "") + std::to_string(differing - before);
  }
  const bool paletteDiffers = !samePalette(zero.levels[0], full.levels[0]);
  check.sampledTexels += sampled;
  check.unwrittenTexels += differing;
  if (differing != 0 || paletteDiffers) {
    ++check.unwrittenKeys;
    if (check.details.size() < 6) {
      char text[260];
      std::snprintf(text, sizeof text, "key base 0x%X width %u size %ux%u levels %zu palette 0x%X: %zu of the %zu texels the draws sample%s were not written (by level: %s)", key.base,
                    key.bufferWidth, 1u << key.widthLog2, 1u << key.heightLog2, zero.levels.size(), key.paletteBase, differing, sampled, paletteDiffers ? " (and palette entries)" : "",
                    perLevel.c_str());
      check.details.push_back(text);
    }
  }
}

// Whether the blocks a key's texels or palette occupy intersect the car cache's (the cars rewrite those every frame).
bool overlapsCarCache(const TextureKey& key, unsigned levels) {
  for (const assets::LevelPlacement& level : assets::courseTextureLevels(key, levels - 1)) {
    if (level.base < assets::kCarPaletteEndBlock && level.base + assets::levelBlocks(level) > assets::kCarCacheFirstBlock) return true;
  }
  for (std::uint32_t entry = 0; entry < 16; ++entry) {
    const std::uint32_t block = assets::gs::paletteEntryBlock(key.paletteBase, std::uint32_t{key.paletteOffset} * 16 + entry);
    if (block >= assets::kCarCacheFirstBlock && block < assets::kCarPaletteEndBlock) return true;
  }
  return false;
}

void mixDigest(std::uint64_t& digest, const CpuTexture& texture) {
  const std::string hash = assets::digestTexture(texture).fullHash;
  digest = core::fnv1a64(hash.data(), hash.size(), digest);
}

// Reads every use's texture from `zero` and from `full` (two memories made of the same chains on different fills) and checks them. Returns
// the textures read from `zero`, in the order of `uses`; fails with the message of the first key that cannot be read.
core::Outcome<assets::CourseTextures> checkUses(const assets::gs::ImageMemory& zero, const assets::gs::ImageMemory& full, const std::vector<TextureUse>& uses, unsigned threads,
                                                TextureCheck& check) {
  std::vector<geo::TextureRequest> requests;
  for (const TextureUse& use : uses) requests.push_back({use.key, use.extraLevels});
  auto fromZero = assets::readCourseTextures(zero, requests, threads);
  auto fromFull = assets::readCourseTextures(full, requests, threads);
  if (!fromZero.ok() || !fromFull.ok()) return core::Outcome<assets::CourseTextures>::failure(fromZero.ok() ? fromFull.error : fromZero.error);
  check.keys = requests.size();
  for (const TextureUse& use : uses) {
    const CourseTexture& a = *fromZero.value.find(use.key);
    compareFills(use.key, use, a, *fromFull.value.find(use.key), check);
    if (overlapsCarCache(use.key, static_cast<unsigned>(a.levels.size()))) ++check.overCarCache;
    if (use.key.paletteOffset != 0) ++check.paletteOffsets;
    if (a.levels.size() > 1) ++check.mipmapped;
    ++check.bufferWidths[use.key.bufferWidth];
    for (const CpuTexture& level : a.levels) mixDigest(check.digest, level);
  }
  return core::Outcome<assets::CourseTextures>::success(std::move(fromZero.value));
}

// The textures of the course's props: their chains play after the course's on the same memory, and the props' draws read what that composed.
// Also counts the course keys whose texture the props' chains change.
void surveyProps(assets::GameFiles& game, const assets::GeometryRelease& release, std::size_t index, std::span<const std::uint8_t> courseChain,
                 const assets::gs::ImageMemory& courseZero, const assets::gs::ImageMemory& courseFull, const assets::CourseTextures& courseOnly,
                 const std::vector<TextureUse>& courseUses, unsigned threads, CourseRow& row) {
  const auto entry = static_cast<std::uint16_t>(release.firstPropsEntry + index);
  auto bytes = game.archive().readUnpacked(entry);
  if (!bytes.ok()) {
    row.problems.push_back(bytes.error);
    return;
  }
  const auto view = geo::FileView::stored(bytes.value);
  auto props = geo::liftCourseProps(view);
  if (!props.ok()) {
    row.problems.push_back("props entry " + std::to_string(entry) + ": " + props.error);
    return;
  }
  row.propsParts = props.value.parts.size();
  row.propsFrameChains = props.value.frameChains.size();
  auto requested = geo::coursePropsTextureRequests(props.value);
  if (requested.ok()) row.propsDrawsWithoutPicture = requested.value.drawsWithoutPicture;
  auto uses = geo::coursePropsTextureCoverage(props.value);
  if (!uses.ok()) {
    row.problems.push_back("props entry " + std::to_string(entry) + ": " + uses.error);
    return;
  }
  std::vector<std::span<const std::uint8_t>> chains{courseChain};
  for (const geo::ByteRange& range : props.value.frameChains) chains.push_back(view.bytes().subspan(range.offset, range.bytes));
  auto zero = assets::composeCourseMemory(chains, 0x00);
  auto full = assets::composeCourseMemory(chains, 0xFF);
  if (!zero.ok() || !full.ok()) {
    row.problems.push_back("props entry " + std::to_string(entry) + ": " + (zero.ok() ? full.error : zero.error));
    return;
  }
  auto read = checkUses(zero.value, full.value, uses.value, threads, row.props);
  if (!read.ok()) {
    row.problems.push_back("props entry " + std::to_string(entry) + ": " + read.error);
    return;
  }

  // What the props' textures would read without the frames: the course's chain alone.
  TextureCheck withoutFrames;
  if (checkUses(courseZero, courseFull, uses.value, threads, withoutFrames).ok()) row.propsUnwrittenWithoutFrames = withoutFrames.unwrittenKeys;

  std::vector<geo::TextureRequest> requests;
  for (const TextureUse& use : courseUses) requests.push_back({use.key, use.extraLevels});
  auto withProps = assets::readCourseTextures(zero.value, requests, threads);
  if (!withProps.ok()) {
    row.problems.push_back("props entry " + std::to_string(entry) + ": " + withProps.error);
    return;
  }
  for (const geo::TextureRequest& request : requests) {
    const auto& a = courseOnly.find(request.key)->levels;
    const auto& b = withProps.value.find(request.key)->levels;
    bool same = a.size() == b.size();
    for (std::size_t l = 0; same && l < a.size(); ++l) same = a[l].indices == b[l].indices && a[l].palette == b[l].palette;
    row.changedByProps += same ? 0 : 1;
  }
  for (const CourseTexture& texture : withProps.value.textures()) {
    const assets::RenderTexture expanded = assets::expandTexture(texture);
    bool translucent = false;
    for (const auto& level : expanded.levels) translucent = translucent || std::any_of(level.begin(), level.end(), [](std::uint32_t texel) { return (texel >> 24) != 255u; });
    const bool fromIndices = std::any_of(texture.levels.begin(), texture.levels.end(), [](const assets::CpuTexture& level) { return assets::hasTranslucentTexel(level); });
    ++row.raceKeys;
    row.translucentKeys += translucent ? 1 : 0;
    row.translucentDisagree += translucent != fromIndices ? 1 : 0;
  }
}

CourseRow surveyCourse(assets::GameFiles& game, const assets::GeometryRelease& release, const TextureKey& redraw, std::size_t index, unsigned threads) {
  CourseRow row;
  row.entry = release.courseEntries[index];
  auto bytes = game.archive().readUnpacked(row.entry);
  if (!bytes.ok()) {
    row.problems.push_back(bytes.error);
    return row;
  }
  const auto view = geo::FileView::stored(bytes.value);
  auto course = geo::liftCourse(view, threads);
  if (!course.ok()) {
    row.problems.push_back(course.error);
    return row;
  }
  row.visibilityLists = course.value.visibility.lists.size();
  for (const geo::VisibilityList& list : course.value.visibility.lists) row.visibilityBlocks += list.blocks.size();
  row.visibilityDigest = geo::hashVisibility(course.value.visibility);

  auto uses = geo::courseTextureCoverage(course.value);
  if (!uses.ok()) {
    row.problems.push_back(uses.error);
    return row;
  }
  const auto chain = view.bytes().subspan(course.value.textureChainOffset, course.value.textureChainBytes);
  const std::span<const std::uint8_t> chains[] = {chain};
  auto zero = assets::composeCourseMemory(chains, 0x00);
  auto full = assets::composeCourseMemory(chains, 0xFF);
  if (!zero.ok() || !full.ok()) {
    row.problems.push_back(zero.ok() ? full.error : zero.error);
    return row;
  }
  auto textures = checkUses(zero.value, full.value, uses.value, threads, row.course);
  if (!textures.ok()) {
    row.problems.push_back(textures.error);
    return row;
  }
  row.read = true;

  // The redraw batches' texture, whole, must read the same on both fills (the chain uploads that picture in every course).
  const std::vector<geo::TextureRequest> redrawRequest = {{redraw, 0}};
  auto redrawZero = assets::readCourseTextures(zero.value, redrawRequest, 1);
  auto redrawFull = assets::readCourseTextures(full.value, redrawRequest, 1);
  row.redrawUnwritten = !redrawZero.ok() || !redrawFull.ok() || redrawZero.value.textures()[0].levels[0].indices != redrawFull.value.textures()[0].levels[0].indices ||
                        redrawZero.value.textures()[0].levels[0].palette != redrawFull.value.textures()[0].levels[0].palette;

  surveyProps(game, release, index, chain, zero.value, full.value, textures.value, uses.value, threads, row);
  return row;
}

struct Totals {
  std::size_t courses = 0, read = 0, keys = 0, mipmapped = 0, unwrittenKeys = 0, overCarCache = 0, paletteOffsets = 0;
  std::size_t visibilityLists = 0, visibilityBlocks = 0, propsParts = 0, propsKeys = 0, propsKeysUnwritten = 0, propsKeysOverCarCache = 0, changedByProps = 0;
  std::size_t propsUnwrittenWithoutFrames = 0, propsDrawsWithoutPicture = 0, redrawUnwritten = 0;
  std::size_t raceKeys = 0, translucentKeys = 0, translucentDisagree = 0;
  std::uint64_t textureDigest = core::kFnvOffset, visibilityDigest = core::kFnvOffset, propsDigest = core::kFnvOffset;
};

// The figures --expect can name and the summary prints, in one place: a name and how to read it from the totals.
struct Figure {
  const char* name;
  std::function<std::string(const Totals&)> value;
};

const std::vector<Figure>& figures() {
  static const std::vector<Figure> table = {
      {"courses", [](const Totals& t) { return std::to_string(t.courses); }},
      {"courses_read", [](const Totals& t) { return std::to_string(t.read); }},
      {"keys", [](const Totals& t) { return std::to_string(t.keys); }},
      {"keys_mipmapped", [](const Totals& t) { return std::to_string(t.mipmapped); }},
      {"keys_unwritten", [](const Totals& t) { return std::to_string(t.unwrittenKeys); }},
      {"keys_over_car_cache", [](const Totals& t) { return std::to_string(t.overCarCache); }},
      {"keys_with_palette_offset", [](const Totals& t) { return std::to_string(t.paletteOffsets); }},
      {"redraw_unwritten_courses", [](const Totals& t) { return std::to_string(t.redrawUnwritten); }},
      {"texture_digest", [](const Totals& t) { return core::toHex16(t.textureDigest); }},
      {"visibility_lists", [](const Totals& t) { return std::to_string(t.visibilityLists); }},
      {"visibility_blocks", [](const Totals& t) { return std::to_string(t.visibilityBlocks); }},
      {"visibility_digest", [](const Totals& t) { return core::toHex16(t.visibilityDigest); }},
      {"props_parts", [](const Totals& t) { return std::to_string(t.propsParts); }},
      {"props_keys", [](const Totals& t) { return std::to_string(t.propsKeys); }},
      {"props_keys_unwritten", [](const Totals& t) { return std::to_string(t.propsKeysUnwritten); }},
      {"props_keys_unwritten_without_frames", [](const Totals& t) { return std::to_string(t.propsUnwrittenWithoutFrames); }},
      {"props_keys_over_car_cache", [](const Totals& t) { return std::to_string(t.propsKeysOverCarCache); }},
      {"props_draws_without_picture", [](const Totals& t) { return std::to_string(t.propsDrawsWithoutPicture); }},
      {"course_keys_changed_by_props", [](const Totals& t) { return std::to_string(t.changedByProps); }},
      {"props_digest", [](const Totals& t) { return core::toHex16(t.propsDigest); }},
      {"race_keys", [](const Totals& t) { return std::to_string(t.raceKeys); }},
      {"race_keys_translucent", [](const Totals& t) { return std::to_string(t.translucentKeys); }},
      {"race_keys_translucent_disagree", [](const Totals& t) { return std::to_string(t.translucentDisagree); }},
  };
  return table;
}

std::string figure(const Totals& t, const std::string& key) {
  for (const Figure& f : figures()) {
    if (key == f.name) return f.value(t);
  }
  return {};
}

void add(Totals& totals, const CourseRow& row) {
  ++totals.courses;
  totals.read += row.read ? 1 : 0;
  totals.keys += row.course.keys;
  totals.mipmapped += row.course.mipmapped;
  totals.unwrittenKeys += row.course.unwrittenKeys;
  totals.overCarCache += row.course.overCarCache;
  totals.paletteOffsets += row.course.paletteOffsets;
  totals.visibilityLists += row.visibilityLists;
  totals.visibilityBlocks += row.visibilityBlocks;
  totals.propsParts += row.propsParts;
  totals.propsKeys += row.props.keys;
  totals.propsKeysUnwritten += row.props.unwrittenKeys;
  totals.propsKeysOverCarCache += row.props.overCarCache;
  totals.changedByProps += row.changedByProps;
  totals.raceKeys += row.raceKeys;
  totals.translucentKeys += row.translucentKeys;
  totals.translucentDisagree += row.translucentDisagree;
  totals.propsUnwrittenWithoutFrames += row.propsUnwrittenWithoutFrames;
  totals.propsDrawsWithoutPicture += row.propsDrawsWithoutPicture;
  totals.redrawUnwritten += row.redrawUnwritten ? 1 : 0;
  totals.textureDigest = core::mixValue(totals.textureDigest, row.course.digest);
  totals.visibilityDigest = core::mixValue(totals.visibilityDigest, row.visibilityDigest);
  totals.propsDigest = core::mixValue(totals.propsDigest, row.props.digest);
}

void print(const CourseRow& row) {
  std::string widths;
  for (const auto& [width, count] : row.course.bufferWidths) widths += " " + std::to_string(width) + ":" + std::to_string(count);
  const TextureCheck& c = row.course;
  std::printf("course %3u  textures %s  keys %4zu (mipmapped %3zu)  sampled texels %9zu, unwritten %6zu in %3zu keys  over car cache %zu  palette offsets %zu  widths%s\n", row.entry,
              core::toHex16(c.digest).c_str(), c.keys, c.mipmapped, c.sampledTexels, c.unwrittenTexels, c.unwrittenKeys, c.overCarCache, c.paletteOffsets, widths.c_str());
  const TextureCheck& p = row.props;
  std::printf("            visibility %s  lists %zu  blocks %zu    props %s  parts %zu  frame chains %zu  keys %zu (sampled texels %zu, unwritten %zu in %zu keys, over car cache %zu)  course keys changed by them %zu\n",
              core::toHex16(row.visibilityDigest).c_str(), row.visibilityLists, row.visibilityBlocks, core::toHex16(p.digest).c_str(), row.propsParts, row.propsFrameChains, p.keys,
              p.sampledTexels, p.unwrittenTexels, p.unwrittenKeys, p.overCarCache, row.changedByProps);
  std::printf("            translucent %zu of the race's %zu keys; read from the indices and the palette, %zu disagree\n", row.translucentKeys, row.raceKeys, row.translucentDisagree);
  for (const std::string& d : c.details) std::printf("    %s\n", d.c_str());
  for (const std::string& d : p.details) std::printf("    props: %s\n", d.c_str());
  for (const std::string& problem : row.problems) std::printf("  %s\n", problem.c_str());
}

}  // namespace

int runCourseAssetsSurvey(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool course-assets-survey <disc: CHD or folder> [--threads N] [--expect key=value]...\n";
  SurveyOptions options;
  if (!parseSurveyOptions(args, usage, options)) return kExitError;

  auto game = assets::GameFiles::open(std::filesystem::path(options.disc));
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  const assets::GeometryRelease& release = game.value->release().geometry;
  auto redraw = geo::readRedrawTexture(game.value->files(), game.value->release(), geo::RedrawSite::Race);
  if (!redraw.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", redraw.error.c_str());
    return kExitError;
  }
  const TextureKey& r = redraw.value;
  std::printf("redraw texture  base 0x%X width %u size %ux%u palette 0x%X\n", r.base, r.bufferWidth, 1u << r.widthLog2, 1u << r.heightLog2, r.paletteBase);

  const auto started = std::chrono::steady_clock::now();
  Totals totals;
  bool problem = false;
  for (std::size_t index = 0; index < release.courseEntries.size(); ++index) {
    const CourseRow row = surveyCourse(*game.value, release, redraw.value, index, options.threads);
    add(totals, row);
    print(row);
    problem = problem || !row.problems.empty();
  }
  const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
  std::printf("courses_read         %zu of %zu\n", totals.read, totals.courses);
  for (const Figure& f : figures()) std::printf("%-36s %s\n", f.name, f.value(totals).c_str());
  std::printf("timing                               %.3f s on %u thread(s)\n", seconds, options.threads);
  return options.expectations.check([&totals](const std::string& key) { return figure(totals, key); }, problem ? kExitDiffers : kExitOk);
}

}  // namespace kamata::tool
