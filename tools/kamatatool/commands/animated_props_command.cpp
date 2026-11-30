#include "commands/animated_props_command.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/geometry/course_geometry.h"
#include "assets/geometry/course_props.h"
#include "assets/geometry/course_redraw_texture.h"
#include "assets/geometry/course_texture_requests.h"
#include "assets/geometry/release_geometry.h"
#include "assets/texture/course_texture_variant_maker.h"
#include "assets/texture/course_textures.h"
#include "command.h"
#include "core/hash.h"
#include "core/value_hash.h"
#include "survey_options.h"

namespace kamata::tool {
namespace {

namespace geo = assets::geometry;

struct Totals {
  std::size_t courses = 0, withChains = 0, defaultsChangeNothing = 0;
  std::size_t keys = 0, keysSmall = 0, keysBig = 0, keysBoth = 0;   // distinct keys read, and the keys each patch (or both) changes
  std::size_t pages = 0, palettes = 0, runs = 0;
  std::uint64_t bytes = 0, largestBytes = 0;
  double seconds = 0.0, largestSeconds = 0.0;
  std::uint64_t digest = core::kFnvOffset;
};

std::string figure(const Totals& t, const std::string& key) {
  if (key == "courses") return std::to_string(t.courses);
  if (key == "courses_with_chains") return std::to_string(t.withChains);
  if (key == "courses_defaults_change_nothing") return std::to_string(t.defaultsChangeNothing);
  if (key == "keys") return std::to_string(t.keys);
  if (key == "keys_small") return std::to_string(t.keysSmall);
  if (key == "keys_big") return std::to_string(t.keysBig);
  if (key == "keys_both") return std::to_string(t.keysBoth);
  if (key == "pages_changed") return std::to_string(t.pages);
  if (key == "palettes_changed") return std::to_string(t.palettes);
  if (key == "runs") return std::to_string(t.runs);
  if (key == "variant_bytes") return std::to_string(t.bytes);
  if (key == "largest_course_variant_bytes") return std::to_string(t.largestBytes);
  if (key == "digest") return core::toHex16(t.digest);
  return {};
}

// What one course's variants are made from: the files (kept alive here), the course's chain, the props file's chains and every texture the race asks for.
struct CourseInputs {
  std::vector<std::uint8_t> courseFile, propsFile;
  std::size_t chainOffset = 0, chainBytes = 0;
  std::vector<geo::ByteRange> chains;
  std::vector<geo::TextureRequest> requests;
};

core::Outcome<CourseInputs> loadInputs(assets::GameFiles& game, const assets::GeometryRelease& release, const geo::TextureKey& redraw, std::size_t index, unsigned threads) {
  using Result = core::Outcome<CourseInputs>;
  CourseInputs in;
  auto courseFile = game.archive().readUnpacked(release.courseEntries[index]);
  auto propsFile = game.archive().readUnpacked(release.firstPropsEntry + index);
  if (!courseFile.ok()) return Result::failure(courseFile.error);
  if (!propsFile.ok()) return Result::failure(propsFile.error);
  in.courseFile = std::move(courseFile.value);
  in.propsFile = std::move(propsFile.value);
  auto course = geo::liftCourse(geo::FileView::stored(in.courseFile), threads);
  auto props = geo::liftCourseProps(geo::FileView::stored(in.propsFile));
  if (!course.ok()) return Result::failure(course.error);
  if (!props.ok()) return Result::failure(props.error);
  auto requested = geo::raceTextureRequests(course.value, props.value, redraw);
  if (!requested.ok()) return Result::failure(requested.error);
  in.requests = std::move(requested.value);
  in.chainOffset = course.value.textureChainOffset;
  in.chainBytes = course.value.textureChainBytes;
  in.chains = props.value.frameChains;
  return Result::success(std::move(in));
}

// The keys of the race's requests that each patch changes (and both).
void countKeys(const assets::CourseTextureVariants& variants, const std::vector<geo::TextureRequest>& requests, std::size_t& distinctKeys, std::size_t& small, std::size_t& big, std::size_t& both) {
  std::vector<geo::TextureKey> distinct;
  for (const geo::TextureRequest& request : requests) distinct.push_back(request.key);
  std::sort(distinct.begin(), distinct.end());
  distinct.erase(std::unique(distinct.begin(), distinct.end()), distinct.end());
  distinctKeys = distinct.size();
  for (const geo::TextureKey& key : distinct) {
    const bool s = variants.changes(key, 0), b = variants.changes(key, 1);
    small += s;
    big += b;
    both += s && b;
  }
}

void mixDigest(std::uint64_t& digest, const assets::CourseTextureVariants& variants) {
  for (const auto& page : variants.pages) {
    for (const auto& group : page.patches) {
      for (const assets::PagePatch& patch : group) {
        for (const assets::IndexRun& run : patch.runs) {
          digest = core::mixValue(digest, static_cast<std::uint64_t>(run.level) << 32 | run.offset);
          digest = core::fnv1a64(run.indices.data(), run.indices.size(), digest);
        }
      }
    }
  }
}

// Where each patch changes each page (the first course: they are the same bytes in all).
void printBoxes(const assets::CourseTextureVariants& variants) {
  for (const auto& page : variants.pages) {
    for (std::uint32_t g = 0; g < 2; ++g) {
      const auto boxes = variants.patchBoxes(page.page, g);
      if (boxes.empty()) continue;
      std::printf("    page 0x%X %ux%u, patch %u: %zu boxes of texels:", page.page.base, 1u << page.page.widthLog2, 1u << page.page.heightLog2, g, boxes.size());
      for (std::size_t b = 0; b < boxes.size() && b < 6; ++b) std::printf(" (%u,%u)-(%u,%u)", boxes[b].x0, boxes[b].y0, boxes[b].x1, boxes[b].y1);
      std::printf("\n");
    }
  }
}

// One course: the variants, timed, and whether the two defaults played over the course chain change its memory. False after printing why when it cannot be made.
bool surveyCourse(const CourseInputs& in, std::uint16_t entry, std::size_t index, unsigned threads, Totals& totals) {
  const std::span<const std::uint8_t> courseChain = std::span<const std::uint8_t>(in.courseFile).subspan(in.chainOffset, in.chainBytes);
  std::vector<std::span<const std::uint8_t>> propChains;
  for (const geo::ByteRange& range : in.chains) propChains.push_back(std::span<const std::uint8_t>(in.propsFile).subspan(range.offset, range.bytes));
  if (propChains.empty()) {
    std::printf("course %3u  no frame chains\n", entry);
    return true;
  }
  const std::span<const std::uint8_t> onlyCourse[] = {courseChain};
  const std::span<const std::uint8_t> withDefaults[] = {courseChain, propChains[assets::kPropSmallChains], propChains[0]};
  auto memory = assets::composeCourseMemory(onlyCourse);
  auto defaulted = assets::composeCourseMemory(withDefaults);
  if (!memory.ok() || !defaulted.ok()) {
    std::printf("course %u: %s\n", entry, (memory.ok() ? defaulted.error : memory.error).c_str());
    return false;
  }
  const bool defaultsChangeNothing = std::equal(memory.value.bytes().begin(), memory.value.bytes().end(), defaulted.value.bytes().begin());
  const auto started = std::chrono::steady_clock::now();
  auto made = assets::makeCourseTextureVariants(memory.value, propChains, in.requests, threads);
  const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
  if (!made.ok()) {
    std::printf("course %u: %s\n", entry, made.error.c_str());
    return false;
  }
  if (index == 0) printBoxes(made.value);
  std::size_t distinct = 0, small = 0, big = 0, both = 0;
  countKeys(made.value, in.requests, distinct, small, big, both);
  const std::uint64_t bytes = made.value.bytes();
  ++totals.withChains;
  totals.defaultsChangeNothing += defaultsChangeNothing;
  totals.keys += distinct;
  totals.keysSmall += small;
  totals.keysBig += big;
  totals.keysBoth += both;
  totals.pages += made.value.pages.size();
  totals.palettes += made.value.palettes.size();
  totals.runs += made.value.runCount();
  totals.bytes += bytes;
  totals.largestBytes = std::max(totals.largestBytes, bytes);
  totals.seconds += seconds;
  totals.largestSeconds = std::max(totals.largestSeconds, seconds);
  mixDigest(totals.digest, made.value);
  std::printf("course %3u  keys %4zu  small patch %3zu keys, big patch %3zu keys, both %3zu  pages %2zu palettes %2zu runs %5zu  %8llu bytes  %.3f s  defaults change nothing: %s\n", entry, distinct, small, big, both,
              made.value.pages.size(), made.value.palettes.size(), made.value.runCount(), static_cast<unsigned long long>(bytes), seconds, defaultsChangeNothing ? "yes" : "NO");
  return true;
}

}  // namespace

int runAnimatedPropsSurvey(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool animated-props-survey <disc: CHD or folder> [--threads N] [--expect key=value]...\n";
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
  Totals totals;
  bool problem = false;
  for (std::size_t index = 0; index < release.courseEntries.size(); ++index) {
    ++totals.courses;
    auto inputs = loadInputs(*game.value, release, redraw.value, index, options.threads);
    if (!inputs.ok()) {
      std::printf("course %zu: %s\n", index, inputs.error.c_str());
      problem = true;
      continue;
    }
    problem = !surveyCourse(inputs.value, release.courseEntries[index], index, options.threads, totals) || problem;
  }
  for (const char* name : {"courses", "courses_with_chains", "courses_defaults_change_nothing", "keys", "keys_small", "keys_big", "keys_both", "pages_changed", "palettes_changed", "runs", "variant_bytes",
                           "largest_course_variant_bytes", "digest"}) {
    std::printf("%-36s %s\n", name, figure(totals, name).c_str());
  }
  std::printf("timing                               %.3f s of variants in all, the largest course %.3f s on %u thread(s)\n", totals.seconds, totals.largestSeconds, options.threads);
  return options.expectations.check([&totals](const std::string& key) { return figure(totals, key); }, problem ? kExitDiffers : kExitOk);
}

}  // namespace kamata::tool
