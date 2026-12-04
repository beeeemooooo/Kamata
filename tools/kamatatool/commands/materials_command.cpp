#include "commands/materials_command.h"

#include <array>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "assets/geometry/texture_key.h"
#include "command.h"
#include "commands/frame_source.h"
#include "commands/materials_keys.h"
#include "commands/materials_sheets.h"
#include "commands/materials_road.h"
#include "commands/materials_table.h"
#include "file_io.h"
#include "load/disc_game.h"
#include "parse_number.h"
#include "render/frontend/material_signals.h"
#include "render/frontend/prepare_scene.h"

namespace kamata::tool {
namespace {

constexpr unsigned kLiftThreads = 4;
constexpr const char* kUsage = "usage: kamatatool materials signals <disc> [--course N | --all] [--out file.tsv] [--threads N]\n";

struct Options {
  std::string disc, out;
  std::size_t course = 0;
  bool all = false;
  bool haveCourse = false;
  unsigned threads = kLiftThreads;
};

bool parseOptions(std::span<const std::string_view> args, Options& o) {
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string a(args[i]);
    const bool hasValue = i + 1 < args.size();
    const std::string_view value = hasValue ? args[i + 1] : std::string_view();
    if (a == "--all") o.all = true;
    else if (a == "--out" && hasValue) o.out = std::string(value), ++i;
    else if (a == "--course" && hasValue) { if (!parseWholeNumber(value, o.course)) return false; o.haveCourse = true; ++i; }
    else if (a == "--threads" && hasValue) { if (!parseWholeNumber(value, o.threads)) return false; ++i; }
    else if (o.disc.empty() && a.rfind("--", 0) != 0) o.disc = a;
    else return false;
  }
  return !o.disc.empty() && o.all != o.haveCourse;
}

// What one course's classification came to.
struct CourseCounts {
  std::size_t keys = 0, settled = 0;
  std::array<std::size_t, render::kMaterialClasses> byClass{};
  std::array<std::size_t, render::kSignalRules> byRule{};
  std::size_t alphaCutOut = 0, alphaBlended = 0;
  std::size_t alphaBlendedLeft = 0;                       // keys with an alpha between clear and opaque that no rule settled (blends, not cut-outs)
  std::size_t otherSettled = 0, otherTotal = 0;           // the cars' and the scenery objects' textures: no course key
  std::array<std::size_t, render::kSignalRules> otherByRule{};
};

void printSummary(FILE* f, std::size_t course, const CourseCounts& c) {
  std::fprintf(f, "course %zu: %zu keys, %zu settled, %zu left; alpha: %zu cut-out, %zu blended (%zu of those left)\n", course, c.keys, c.settled, c.keys - c.settled, c.alphaCutOut, c.alphaBlended, c.alphaBlendedLeft);
  std::fprintf(f, "  by class:");
  for (std::size_t k = 0; k < render::kMaterialClasses; ++k)
    if (c.byClass[k] != 0) std::fprintf(f, " %s %zu", std::string(render::className(static_cast<render::MaterialClass>(k))).c_str(), c.byClass[k]);
  std::fprintf(f, "\n  by rule:");
  for (std::size_t r = 1; r < render::kSignalRules; ++r)
    if (c.byRule[r] != 0) std::fprintf(f, " %s %zu", std::string(render::ruleName(static_cast<render::SignalRule>(r))).c_str(), c.byRule[r]);
  std::fprintf(f, "\n  textures of cars and scenery objects (no course key): %zu, %zu settled:", c.otherTotal, c.otherSettled);
  for (std::size_t r = 1; r < render::kSignalRules; ++r)
    if (c.otherByRule[r] != 0) std::fprintf(f, " %s %zu", std::string(render::ruleName(static_cast<render::SignalRule>(r))).c_str(), c.otherByRule[r]);
  std::fprintf(f, "\n");
}

// Classifies course `course` and appends its rows to `tsv`; false (with a message on stderr) when the course cannot be loaded.
bool classifyCourse(const Options& o, std::size_t course, std::string& tsv, CourseCounts& counts) {
  auto source = loadFrameSource(o.disc, course, o.threads);
  if (!source.ok()) {
    std::fprintf(stderr, "kamatatool: course %zu: %s\n", course, source.error.c_str());
    return false;
  }
  auto prepared = render::prepareScene(source.value.assets);
  if (!prepared.ok()) {
    std::fprintf(stderr, "kamatatool: course %zu: %s\n", course, prepared.error.c_str());
    return false;
  }
  const render::Scene& scene = prepared.value;
  const std::vector<render::TextureEvidence> evidence = render::collectEvidence(scene);
  std::vector<render::MaterialSignal> signals;
  for (const render::TextureEvidence& e : evidence) signals.push_back(render::resolveSignal(e));
  const auto& keys = source.value.assets.courseTextures.keys();
  if (scene.textures.size() < keys.size()) {   // the course's textures are the scene's first ids, in the keys' order (scene.h)
    std::fprintf(stderr, "kamatatool: course %zu: the scene has fewer textures (%zu) than the course has keys (%zu)\n", course, scene.textures.size(), keys.size());
    return false;
  }
  counts.keys = keys.size();
  for (std::size_t t = 0; t < signals.size(); ++t) {
    const render::MaterialSignal& s = signals[t];
    if (t >= keys.size()) {
      ++counts.otherTotal;
      if (s.settled()) ++counts.otherSettled, ++counts.otherByRule[static_cast<std::size_t>(s.rule)];
      continue;
    }
    const render::AlphaProfile alpha = render::alphaProfileOf(scene.textures[t]);
    counts.alphaCutOut += alpha == render::AlphaProfile::CutOut;
    counts.alphaBlended += alpha == render::AlphaProfile::Blended;
    if (s.settled()) {
      ++counts.settled;
      ++counts.byClass[static_cast<std::size_t>(s.classId)];
      ++counts.byRule[static_cast<std::size_t>(s.rule)];
    } else if (alpha == render::AlphaProfile::Blended) {
      ++counts.alphaBlendedLeft;
    }
    char confidence[16];
    std::snprintf(confidence, sizeof confidence, "%.2f", static_cast<double>(s.confidence));
    tsv += std::to_string(course) + '\t' + keyName(keys[t]) + '\t' + (s.settled() ? std::string(render::className(s.classId)) : std::string("-")) + '\t' + std::string(render::ruleName(s.rule)) + '\t' + confidence + '\t' +
           alphaName(alpha) + '\t' + evidenceText(evidence[t]) + '\n';
  }
  return true;
}

int runSignals(std::span<const std::string_view> args) {
  Options o;
  if (!parseOptions(args, o)) {
    std::fputs(kUsage, stderr);
    return kExitError;
  }
  std::size_t first = o.course, last = o.course + 1;
  if (o.all) {
    auto game = load::DiscGame::open(o.disc);
    if (!game.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
      return kExitError;
    }
    first = 0;
    last = game.value->release().geometry.courseEntries.size();
  }
  std::string tsv = "course\tkey\tclass\trule\tconfidence\talpha\tevidence\n";
  std::vector<std::pair<std::size_t, CourseCounts>> summaries;
  for (std::size_t course = first; course < last; ++course) {
    CourseCounts counts;
    if (!classifyCourse(o, course, tsv, counts)) return kExitError;
    summaries.emplace_back(course, counts);
  }
  if (o.out.empty()) {
    std::fputs(tsv.c_str(), stdout);
  } else if (auto written = writeFile(o.out, std::vector<std::uint8_t>(tsv.begin(), tsv.end())); !written.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str());
    return kExitError;
  }
  FILE* summary = o.out.empty() ? stderr : stdout;   // with the rows on stdout, the summary goes beside them on stderr
  for (const auto& [course, counts] : summaries) printSummary(summary, course, counts);
  return kExitOk;
}

}  // namespace

int runMaterials(std::span<const std::string_view> args) {
  if (!args.empty() && args[0] == "signals") return runSignals(args.subspan(1));
  if (!args.empty() && args[0] == "sheets") return runMaterialsSheets(args.subspan(1));
  if (!args.empty() && args[0] == "road") return runMaterialsRoad(args.subspan(1));
  if (!args.empty() && args[0] == "table") return runMaterialsTable(args.subspan(1));
  std::fputs(kUsage, stderr);
  std::fputs(kSheetsUsage, stderr);
  std::fputs(kTableUsage, stderr);
  std::fputs(kRoadUsage, stderr);
  return kExitError;
}

}  // namespace kamata::tool
