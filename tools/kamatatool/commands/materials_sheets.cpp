#include "commands/materials_sheets.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "assets/texture/texture_rect.h"
#include "command.h"
#include "commands/frame_source.h"
#include "commands/materials_keys.h"
#include "core/contract.h"
#include "core/png_writer.h"
#include "file_io.h"
#include "load/disc_game.h"
#include "parse_number.h"
#include "render/frontend/material_signals.h"
#include "render/frontend/prepare_scene.h"

namespace kamata::tool {
namespace {

namespace fs = std::filesystem;

constexpr unsigned kLiftThreads = 4;
constexpr std::uint32_t kCell = 128, kPerRow = 8, kPerSheet = kPerRow * kPerRow;
constexpr std::uint32_t kGap = 6, kLabel = 20;   // the gap between cells, and the strip under each picture that holds its number (outside the picture)
constexpr std::uint32_t kPitchX = kCell + kGap, kPitchY = kCell + kLabel;

struct Options {
  std::string disc, out;
  std::size_t course = 0;
  bool all = false, haveCourse = false, cars = false;
  unsigned threads = kLiftThreads;
};

bool parseOptions(std::span<const std::string_view> args, Options& o) {
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string a(args[i]);
    const bool hasValue = i + 1 < args.size();
    const std::string_view value = hasValue ? args[i + 1] : std::string_view();
    if (a == "--all") o.all = true;
    else if (a == "--cars") o.cars = true;
    else if (a == "--out" && hasValue) o.out = std::string(value), ++i;
    else if (a == "--course" && hasValue) { if (!parseWholeNumber(value, o.course)) return false; o.haveCourse = true; ++i; }
    else if (a == "--threads" && hasValue) { if (!parseWholeNumber(value, o.threads) || o.threads == 0) return false; ++i; }
    else if (o.disc.empty() && a.rfind("--", 0) != 0) o.disc = a;
    else return false;
  }
  return !o.disc.empty() && !o.out.empty() && o.all != o.haveCourse;
}

// A cell: 128 x 128 colour words (red in the low byte, alpha in the high one).
using CellPicture = std::array<std::uint32_t, kCell * kCell>;

// `texels` (width x height, colour words, the scene's alpha 255 opaque) by nearest to 128 x 128.
CellPicture scaled(std::span<const std::uint32_t> texels, std::uint32_t width, std::uint32_t height) {
  if (width == 0 || height == 0 || texels.size() < std::size_t{width} * height) core::contractViolation("materials sheets: a texture's texels do not cover its size");
  CellPicture cell{};
  for (std::uint32_t y = 0; y < kCell; ++y)
    for (std::uint32_t x = 0; x < kCell; ++x) cell[y * kCell + x] = texels[(y * height / kCell) * width + x * width / kCell];   // (the products stay under 2^20: sizes are at most 1024)
  return cell;
}

// A one-pixel red frame over the rectangle (x, y, w, h) of a texture `fullWidth` x `fullHeight` as it lies in the cell (at least two cells wide, so that a small rectangle shows).
void outline(CellPicture& cell, std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h, std::uint32_t fullWidth, std::uint32_t fullHeight) {
  if (fullWidth == 0 || fullHeight == 0) core::contractViolation("materials sheets: a page of no size");
  const std::uint32_t x0 = std::min(kCell - 1, x * kCell / fullWidth), y0 = std::min(kCell - 1, y * kCell / fullHeight);
  const std::uint32_t endX = (x + w) * kCell / fullWidth, endY = (y + h) * kCell / fullHeight;   // one past the last cell column or row the rectangle touches
  const std::uint32_t x1 = std::min(kCell - 1, std::max(x0 + 1, endX == 0 ? 0u : endX - 1)), y1 = std::min(kCell - 1, std::max(y0 + 1, endY == 0 ? 0u : endY - 1));
  constexpr std::uint32_t kRed = 0xFF0000FFu;
  for (std::uint32_t i = x0; i <= x1; ++i) cell[y0 * kCell + i] = cell[y1 * kCell + i] = kRed;
  for (std::uint32_t j = y0; j <= y1; ++j) cell[j * kCell + x0] = cell[j * kCell + x1] = kRed;
}

// The digits 0 to 9 in a 3 x 5 grid, five rows of three bits, most significant bit at the left.
constexpr std::array<std::array<std::uint8_t, 5>, 10> kDigits = {{{7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}}};
constexpr std::uint32_t kDigitScale = 3;

// A sheet under construction: its cells and the TSV rows of the sheets written so far.
class SheetSet {
 public:
  SheetSet(fs::path dir, std::string prefix, std::string tsvName) : dir_(std::move(dir)), prefix_(std::move(prefix)), tsvName_(std::move(tsvName)) {
    tsv_ = "sheet\tcell\tcourse\tkey\tsize\tcrop\talpha\tevidence\tfirst_user\n";
  }

  // `columns`: course (or `car`), key, size, crop, alpha, evidence and first user of the cell, tab separated (`row()` makes them).
  core::Status add(const CellPicture& picture, const std::string& columns) {
    char head[32];
    std::snprintf(head, sizeof head, "%s-%02u\t%u\t", prefix_.c_str(), sheet_, static_cast<unsigned>(cells_.size()));
    tsv_ += head + columns + '\n';
    cells_.push_back(picture);
    return cells_.size() == kPerSheet ? flush() : core::done();
  }

  // Writes the cells waiting as a sheet, and the TSV with every row so far.
  core::Status flush() {
    std::error_code made;
    fs::create_directories(dir_, made);   // before the sheet and the TSV, whichever comes first (a set may have no cell: its TSV is its header)
    if (made) return core::failed("cannot create " + dir_.string() + ": " + made.message());
    if (!cells_.empty()) {
      char name[32];
      std::snprintf(name, sizeof name, "%s-%02u.png", prefix_.c_str(), sheet_);
      if (auto s = writeSheet(dir_ / name); !s.ok()) return s;
      ++sheet_;
      cells_.clear();
    }
    const auto written = writeFile((dir_ / tsvName_).string(), std::vector<std::uint8_t>(tsv_.begin(), tsv_.end()));
    return written.ok() ? core::done() : core::failed(written.error);
  }

  unsigned sheets() const { return sheet_; }

 private:
  core::Status writeSheet(const fs::path& path) {
    const std::uint32_t rows = (static_cast<std::uint32_t>(cells_.size()) + kPerRow - 1) / kPerRow;
    const std::uint32_t width = kPerRow * kPitchX + kGap, height = rows * kPitchY + kGap;
    std::vector<std::uint8_t> rgba(std::size_t{width} * height * 4);
    for (std::size_t i = 0; i < rgba.size(); i += 4) { rgba[i] = 36; rgba[i + 1] = 36; rgba[i + 2] = 44; rgba[i + 3] = 255; }
    for (std::size_t c = 0; c < cells_.size(); ++c) {
      const std::uint32_t ox = kGap + (static_cast<std::uint32_t>(c) % kPerRow) * kPitchX, oy = kGap + (static_cast<std::uint32_t>(c) / kPerRow) * kPitchY;
      for (std::uint32_t y = 0; y < kCell; ++y)
        for (std::uint32_t x = 0; x < kCell; ++x) put(rgba, width, ox + x, oy + y, composite(cells_[c][y * kCell + x], x, y));
      drawNumber(rgba, width, ox, oy + kCell + 3, static_cast<unsigned>(c));
    }
    return core::writePng(path, width, height, rgba);
  }

  // The texel over a checker of two greys, so that the cut-outs and the blends show.
  static std::array<std::uint8_t, 3> composite(std::uint32_t word, std::uint32_t x, std::uint32_t y) {
    const std::uint32_t a = word >> 24, back = ((x / 8 + y / 8) & 1) != 0 ? 0x70u : 0x98u;
    return {static_cast<std::uint8_t>(((word & 255u) * a + back * (255 - a)) / 255), static_cast<std::uint8_t>((((word >> 8) & 255u) * a + back * (255 - a)) / 255),
            static_cast<std::uint8_t>((((word >> 16) & 255u) * a + back * (255 - a)) / 255)};
  }
  static void put(std::vector<std::uint8_t>& rgba, std::uint32_t width, std::uint32_t x, std::uint32_t y, const std::array<std::uint8_t, 3>& colour) {
    std::uint8_t* p = &rgba[(std::size_t{y} * width + x) * 4];
    p[0] = colour[0], p[1] = colour[1], p[2] = colour[2], p[3] = 255;
  }
  static void drawNumber(std::vector<std::uint8_t>& rgba, std::uint32_t width, std::uint32_t x, std::uint32_t y, unsigned number) {
    const std::string text = std::to_string(number);
    for (std::size_t d = 0; d < text.size(); ++d) {
      const auto& glyph = kDigits[static_cast<std::size_t>(text[d] - '0')];
      for (std::uint32_t row = 0; row < 5; ++row)
        for (std::uint32_t col = 0; col < 3; ++col) {
          if ((glyph[row] & (4u >> col)) == 0) continue;
          for (std::uint32_t dy = 0; dy < kDigitScale; ++dy)
            for (std::uint32_t dx = 0; dx < kDigitScale; ++dx) put(rgba, width, x + static_cast<std::uint32_t>(d) * 4 * kDigitScale + col * kDigitScale + dx, y + row * kDigitScale + dy, {255, 255, 255});
        }
    }
  }

  fs::path dir_;
  std::string prefix_, tsvName_, tsv_;
  std::vector<CellPicture> cells_;
  unsigned sheet_ = 0;
};

std::string twoDigits(std::size_t n) {
  char text[16];
  std::snprintf(text, sizeof text, "%02zu", n);
  return text;
}

std::string sizeText(std::uint32_t w, std::uint32_t h) { return std::to_string(w) + "x" + std::to_string(h); }

struct Counts {
  std::size_t sheeted = 0, paged = 0;
  unsigned sheets = 0, pages = 0;
};

// The columns of a cell's TSV row after its sheet and number (`SheetSet::add`).
std::string row(const std::string& course, const std::string& key, const std::string& size, const std::string& crop, const std::string& alpha, const std::string& evidence, const std::string& firstUser = {}) {
  return course + '\t' + key + '\t' + size + '\t' + crop + '\t' + alpha + '\t' + evidence + '\t' + firstUser;
}

bool report(const core::Status& s) {
  if (!s.ok()) std::fprintf(stderr, "kamatatool: %s\n", s.error.c_str());
  return s.ok();
}

// The sheets of one course: the keys M0 left or found in conflict, and the pages of the facade and conflict keys.
bool courseSheets(const Options& o, std::size_t course, Counts& counts) {
  auto source = loadFrameSource(o.disc, course, o.threads);
  if (!source.ok()) { std::fprintf(stderr, "kamatatool: course %zu: %s\n", course, source.error.c_str()); return false; }
  auto prepared = render::prepareScene(source.value.assets);
  if (!prepared.ok()) { std::fprintf(stderr, "kamatatool: course %zu: %s\n", course, prepared.error.c_str()); return false; }
  const render::Scene& scene = prepared.value;
  const auto& keys = source.value.assets.courseTextures.keys();
  if (scene.textures.size() < keys.size()) { std::fprintf(stderr, "kamatatool: course %zu: the scene has fewer textures than the course has keys\n", course); return false; }
  const std::vector<render::TextureEvidence> evidence = render::collectEvidence(scene);
  const fs::path dir = fs::path(o.out) / ("course-" + twoDigits(course));
  SheetSet sheets(dir, "sheet", "sheets.tsv"), pages(dir, "page", "pages.tsv");
  const std::string group = std::to_string(course);
  const auto& indexed = source.value.assets.courseTextures.textures();
  if (indexed.size() != keys.size()) { std::fprintf(stderr, "kamatatool: course %zu: the texture table's keys and textures differ in number\n", course); return false; }
  for (std::size_t t = 0; t < keys.size(); ++t) {
    const render::MaterialSignal signal = render::resolveSignal(evidence[t]);
    const bool left = !signal.settled() || signal.rule == render::SignalRule::Conflict;
    const bool page = signal.rule == render::SignalRule::Conflict || signal.rule == render::SignalRule::GlassRedrawnBase;
    if (!left && !page) continue;
    const render::SceneTexture& texture = scene.textures[t];
    if (texture.levels.empty() || texture.levels[0].texels.empty()) { std::fprintf(stderr, "kamatatool: course %zu: key %zu has no texels in the scene\n", course, t); return false; }
    const render::SceneTextureLevel& level0 = texture.levels[0];
    const std::string alpha = alphaName(render::alphaProfileOf(texture)), text = evidenceText(evidence[t]);
    const std::string crop = texture.crop.cropped() ? "x" + std::to_string(texture.crop.x) + "y" + std::to_string(texture.crop.y) + "/" + sizeText(texture.crop.fullWidth, texture.crop.fullHeight) : "whole";
    if (left) {
      if (!report(sheets.add(scaled(level0.texels, level0.width, level0.height), row(group, keyName(keys[t]), sizeText(level0.width, level0.height), crop, alpha, text)))) return false;
      ++counts.sheeted;
    }
    if (page) {   // the whole page, the sampled rectangle outlined: where in the page the draws read
      const assets::RenderTexture whole = assets::expandTexture(indexed[t]);
      if (whole.levels.empty() || whole.width != (texture.crop.cropped() ? texture.crop.fullWidth : level0.width) || whole.height != (texture.crop.cropped() ? texture.crop.fullHeight : level0.height)) {
        std::fprintf(stderr, "kamatatool: course %zu: key %zu's page is not the size the scene's crop says\n", course, t);
        return false;
      }
      CellPicture cell = scaled(whole.levels[0], whole.width, whole.height);
      outline(cell, texture.crop.cropped() ? texture.crop.x : 0, texture.crop.cropped() ? texture.crop.y : 0, level0.width, level0.height, whole.width, whole.height);
      if (!report(pages.add(cell, row(group, keyName(keys[t]), sizeText(whole.width, whole.height), crop, alpha, text)))) return false;
      ++counts.paged;
    }
  }
  for (SheetSet* set : {&sheets, &pages})
    if (!report(set->flush())) return false;
  counts.sheets = sheets.sheets();
  counts.pages = pages.sheets();
  return true;
}

// The cars' textures of every model of the release (one car each, on course 0): the pool keeps each distinct picture once, so a picture is named by its index in the pool (`carpoolN`) and the first car that draws it.
bool carSheets(const Options& o, Counts& counts, std::size_t& pool) {
  auto loaded = loadAssetsOfAllModels(o.disc, 0, o.threads);
  if (!loaded.ok()) { std::fprintf(stderr, "kamatatool: cars: %s\n", loaded.error.c_str()); return false; }
  const assets::RenderAssets& assets = loaded.value;
  auto prepared = render::prepareScene(assets);
  if (!prepared.ok()) { std::fprintf(stderr, "kamatatool: cars: %s\n", prepared.error.c_str()); return false; }
  const render::Scene& scene = prepared.value;
  const std::size_t first = assets.courseTextures.size();   // the cars' pool follows the course's textures in the scene (scene.h)
  if (scene.textures.size() < first + assets.carTextures.size()) { std::fprintf(stderr, "kamatatool: cars: the scene has fewer textures than the pool\n"); return false; }
  const std::vector<render::TextureEvidence> evidence = render::collectEvidence(scene);
  std::vector<std::string> firstUser(assets.carTextures.size());   // the first (model, level, state, key) that names each picture
  for (const assets::RenderCar& car : assets.cars)
    for (std::size_t level = 0; level < car.levels.size(); ++level)
      for (std::size_t state = 0; state < car.levels[level].size(); ++state)
        for (const auto& [key, index] : car.levels[level][state].textures) {
          if (index >= firstUser.size()) {
            std::fprintf(stderr, "kamatatool: cars: model %d level %zu key %s names pool picture %u, and the pool has %zu\n", car.model, level, keyName(key).c_str(), index, firstUser.size());
            return false;
          }
          if (firstUser[index].empty()) firstUser[index] = "model " + std::to_string(car.model) + " level " + std::to_string(level) + " state " + std::to_string(state) + " key " + keyName(key);
        }
  SheetSet sheets(fs::path(o.out) / "cars", "sheet", "sheets.tsv");
  for (std::size_t p = 0; p < assets.carTextures.size(); ++p) {
    const render::SceneTexture& texture = scene.textures[first + p];
    if (texture.levels.empty() || texture.levels[0].texels.empty()) { std::fprintf(stderr, "kamatatool: cars: pool %zu has no texels\n", p); return false; }
    const render::SceneTextureLevel& level0 = texture.levels[0];
    if (!report(sheets.add(scaled(level0.texels, level0.width, level0.height),
                           row("car", "carpool" + std::to_string(p), sizeText(level0.width, level0.height), "whole", alphaName(render::alphaProfileOf(texture)), evidenceText(evidence[first + p]),
                               firstUser[p].empty() ? "unused" : firstUser[p]))))
      return false;
    ++counts.sheeted;
  }
  if (!report(sheets.flush())) return false;
  pool = assets.carTextures.size();
  counts.sheets = sheets.sheets();
  return true;
}

}  // namespace

int runMaterialsSheets(std::span<const std::string_view> args) {
  Options o;
  if (!parseOptions(args, o)) {
    std::fputs(kSheetsUsage, stderr);
    return kExitError;
  }
  std::size_t first = o.course, last = o.course + 1;
  if (o.all) {
    auto game = load::DiscGame::open(o.disc);
    if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
    first = 0;
    last = game.value->release().geometry.courseEntries.size();
    o.cars = true;
  }
  std::size_t sheetsTotal = 0, pagesTotal = 0;
  for (std::size_t course = first; course < last; ++course) {
    Counts counts;
    if (!courseSheets(o, course, counts)) return kExitError;
    std::printf("course %zu: %zu cells on %u sheets, %zu page cells on %u page sheets\n", course, counts.sheeted, counts.sheets, counts.paged, counts.pages);
    sheetsTotal += counts.sheets, pagesTotal += counts.pages;
  }
  std::printf("courses: %zu sheets, %zu page sheets\n", sheetsTotal, pagesTotal);
  if (o.cars) {
    Counts counts;
    std::size_t pool = 0;
    if (!carSheets(o, counts, pool)) return kExitError;
    std::printf("cars: %zu textures (carpool0 to carpool%zu, the index in the assets' car texture pool) on %u sheets\n", pool, pool == 0 ? 0 : pool - 1, counts.sheets);
  }
  return kExitOk;
}

}  // namespace kamata::tool
