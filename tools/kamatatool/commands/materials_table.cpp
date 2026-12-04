#include "commands/materials_table.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "assets/geometry/texture_key_text.h"
#include "command.h"
#include "commands/frame_source.h"
#include "file_io.h"
#include "load/disc_game.h"
#include "parse_number.h"
#include "render/frontend/material_table.h"
#include "render/frontend/prepare_scene.h"

namespace kamata::tool {
namespace {

constexpr unsigned kLiftThreads = 4;

struct Options {
  std::string disc, carRoles, labels = "docs/materials/labels.tsv";
  std::size_t course = 0;
  bool all = false, haveCourse = false, check = false;
  unsigned threads = kLiftThreads;
};

bool parseOptions(std::span<const std::string_view> args, Options& o) {
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string a(args[i]);
    const bool hasValue = i + 1 < args.size();
    const std::string_view value = hasValue ? args[i + 1] : std::string_view();
    if (a == "--all") o.all = true;
    else if (a == "--check") o.check = true;
    else if (a == "--car-roles" && hasValue) o.carRoles = std::string(value), ++i;
    else if (a == "--labels" && hasValue) o.labels = std::string(value), ++i;
    else if (a == "--course" && hasValue) { if (!parseWholeNumber(value, o.course)) return false; o.haveCourse = true; ++i; }
    else if (a == "--threads" && hasValue) { if (!parseWholeNumber(value, o.threads)) return false; ++i; }
    else if (o.disc.empty() && a.rfind("--", 0) != 0) o.disc = a;
    else return false;
  }
  if (o.disc.empty()) return false;
  return o.carRoles.empty() ? o.all != o.haveCourse : !o.all && !o.haveCourse && !o.check;
}

// Class and source counts, summed over what is added.
struct Totals {
  render::TableCounts counts;
  std::size_t over = 0, other = 0;   // `other`: textures past the keys and the car pool that no signal reached (scenery and props: nothing to label them by); reported, not a failure of --check
  std::vector<std::string> unclassified;
  void add(const render::TableCounts& c) {
    for (std::size_t k = 0; k < render::kMaterialClasses; ++k) counts.byClass[k] += c.byClass[k];
    for (std::size_t k = 0; k < counts.bySource.size(); ++k) counts.bySource[k] += c.bySource[k];
    counts.total += c.total;
  }
};

void printCounts(const char* label, const render::TableCounts& c) {
  std::printf("%s: %zu textures; by source:", label, c.total);
  for (std::size_t s = 0; s < c.bySource.size(); ++s) std::printf(" %s %zu", std::string(render::sourceName(static_cast<render::ClassSource>(s))).c_str(), c.bySource[s]);
  std::printf("; by class:");
  for (std::size_t k = 0; k < render::kMaterialClasses; ++k)
    if (c.byClass[k] != 0) std::printf(" %s %zu", std::string(render::className(static_cast<render::MaterialClass>(k))).c_str(), c.byClass[k]);
  std::printf("\n");
}

bool prepare(const assets::RenderAssets& assets, render::Scene& scene, const char* what) {
  auto prepared = render::prepareScene(assets);
  if (!prepared.ok()) {
    std::fprintf(stderr, "kamatatool: %s: %s\n", what, prepared.error.c_str());
    return false;
  }
  scene = std::move(prepared.value);
  return true;
}

bool courseTable(const Options& o, std::size_t course, Totals& courses) {
  auto source = loadFrameSource(o.disc, course, o.threads);
  if (!source.ok()) {
    std::fprintf(stderr, "kamatatool: course %zu: %s\n", course, source.error.c_str());
    return false;
  }
  render::Scene scene;
  if (!prepare(source.value.assets, scene, "course")) return false;
  const render::MaterialTable table = render::buildMaterialTable(scene, source.value.assets, course);
  const render::TableCounts keyCounts = render::countTable(table, 0, table.courseKeys);
  const std::string label = "course " + std::to_string(course) + " (" + std::to_string(table.courseKeys) + " keys)";
  printCounts(label.c_str(), keyCounts);
  courses.add(keyCounts);
  courses.over += table.courseLabelOverSignal;
  courses.unclassified.insert(courses.unclassified.end(), table.unclassifiedCourse.begin(), table.unclassifiedCourse.end());
  courses.other += table.unclassifiedOther.size();
  return true;
}

bool allModelsTable(const Options& o, Totals& out) {
  auto assets = loadAssetsOfAllModels(o.disc, 0, o.threads);
  if (!assets.ok()) {
    std::fprintf(stderr, "kamatatool: cars: %s\n", assets.error.c_str());
    return false;
  }
  render::Scene scene;
  if (!prepare(assets.value, scene, "cars")) return false;
  const render::MaterialTable table = render::buildMaterialTable(scene, assets.value, 0);
  const render::TableCounts counts = render::countTable(table, table.courseKeys, table.courseKeys + table.carTextures);
  printCounts("cars, all models (the pool of the sheets)", counts);
  out.add(counts);
  out.over = table.carLabelOverSignal;
  out.unclassified = table.unclassifiedCar;
  return true;
}

void printTotals(const char* label, const Totals& t) {
  printCounts(label, t.counts);
  std::printf("  a label replaced a tier-B signal on %zu textures\n", t.over);
  std::printf("  unclassified: %zu (and %zu textures of scenery objects and props that have no key)\n", t.unclassified.size(), t.other);
  for (const std::string& name : t.unclassified) std::printf("    %s\n", name.c_str());
}

int runTable(const Options& o) {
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
  Totals courses;
  for (std::size_t course = first; course < last; ++course)
    if (!courseTable(o, course, courses)) return kExitError;
  printTotals("all courses (course textures: the keys of each course's table, as the signals were counted)", courses);
  Totals cars;
  if (o.all) {
    if (!allModelsTable(o, cars)) return kExitError;
    printTotals("cars, all models", cars);
  }
  return o.check && (!courses.unclassified.empty() || !cars.unclassified.empty()) ? 1 : kExitOk;
}

// ---- car roles ----

struct CarLabel {
  std::string cls, confidence;
};

// The car rows of the labels file: "carpoolN" to its class and confidence.
bool readCarLabels(const std::string& path, std::map<std::string, CarLabel>& out) {
  auto bytes = readFile(path);
  if (!bytes.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", bytes.error.c_str());
    return false;
  }
  const std::string text(bytes.value.begin(), bytes.value.end());
  std::size_t at = text.find('\n');
  while (at != std::string::npos && at + 1 < text.size()) {
    const std::size_t end = text.find('\n', at + 1);
    const std::string line = text.substr(at + 1, end == std::string::npos ? std::string::npos : end - at - 1);
    at = end;
    std::vector<std::string> fields;
    for (std::size_t from = 0;;) {
      const std::size_t tab = line.find('\t', from);
      fields.push_back(line.substr(from, tab == std::string::npos ? std::string::npos : tab - from));
      if (tab == std::string::npos) break;
      from = tab + 1;
    }
    if (fields.size() >= 4 && fields[0] == "car") out[fields[1]] = {fields[2], fields[3]};
  }
  return true;
}

// Every role (model, level, state, key) of the cars, with the pool picture it names.
std::map<std::string, std::uint32_t> rolesOf(const assets::RenderAssets& assets) {
  std::map<std::string, std::uint32_t> roles;
  for (const assets::RenderCar& car : assets.cars)
    for (std::size_t level = 0; level < car.levels.size(); ++level)
      for (std::size_t state = 0; state < car.levels[level].size(); ++state)
        for (const auto& [key, index] : car.levels[level][state].textures) roles[render::carRoleText(car.model, level, state, key)] = index;
  return roles;
}

int runCarRoles(const Options& o) {
  std::map<std::string, CarLabel> labels;
  if (!readCarLabels(o.labels, labels)) return kExitError;
  auto assets = loadAssetsOfAllModels(o.disc, 0, o.threads);
  auto second = loadAssetsOfAllModels(o.disc, 0, o.threads, 1, 2);   // another colour entry and number: the roles must not move
  if (!assets.ok() || !second.ok()) {
    std::fprintf(stderr, "kamatatool: cars: %s\n", (assets.ok() ? second.error : assets.error).c_str());
    return kExitError;
  }
  const std::map<std::string, std::uint32_t> roles = rolesOf(assets.value);
  const std::map<std::string, std::uint32_t> other = rolesOf(second.value);
  const bool sameRoles = roles.size() == other.size() && std::equal(roles.begin(), roles.end(), other.begin(), [](const auto& a, const auto& b) { return a.first == b.first; });
  std::string tsv = "role\tclass\tconfidence\n";
  std::set<std::uint32_t> unlabelled;
  for (const auto& [role, index] : roles) {
    const auto label = labels.find("carpool" + std::to_string(index));
    if (label == labels.end()) { unlabelled.insert(index); continue; }
    tsv += role + '\t' + label->second.cls + '\t' + label->second.confidence + '\n';
  }
  std::printf("%zu roles name %zu pool pictures (%zu labelled rows); a second colour entry and number name %s roles (%zu pictures); %zu pictures have no label\n", roles.size(), assets.value.carTextures.size(),
              labels.size(), sameRoles ? "the same" : "DIFFERENT", second.value.carTextures.size(), unlabelled.size());
  if (auto written = writeFile(o.carRoles, std::vector<std::uint8_t>(tsv.begin(), tsv.end())); !written.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str());
    return kExitError;
  }
  return sameRoles ? kExitOk : 1;
}

}  // namespace

int runMaterialsTable(std::span<const std::string_view> args) {
  Options o;
  if (!parseOptions(args, o)) {
    std::fputs(kTableUsage, stderr);
    return kExitError;
  }
  return o.carRoles.empty() ? runTable(o) : runCarRoles(o);
}

}  // namespace kamata::tool
