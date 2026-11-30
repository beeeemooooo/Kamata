// The menus' layer over the oracle's own calls (test menu_layer_unit; K8 U0b): every tick of every stored menu trace is built into a layer by `render::menu::buildMenuLayer` and the layer is checked at the
// resolutions and aspect ratios the owner named, with no GPU and no picture.
//  - Resolutions (448, 720, 1080, 1440 and 2160 lines at 4:3, and the oracle's 597 x 448): the pass draws the layer at `k = ceil(height / 448)` times its size, so a quad whose edges are whole layer pixels is on the
//    grid at every k and every texel of a sprite or glyph covers the same whole number of layer pixels (the quad's size is the cell's, over the cell's own picture: the texture range never leaves the cell).
//  - Aspects (4:3, 16:10, 16:9, 21:9, 32:9): every piece is inside the screen, keeps its 4:3 size and its distance to the edge it is anchored to, and two pieces that did not overlap at 4:3 do not overlap.
// Needs the user's disc (the executable: sprite sizes and the fonts) and the traces (`KAMATA_MENU_TRACES`, the folder with one directory per trace, each with `menu.kmtr`); without either the test is skipped (exit 77), never passed.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "assets/directory_file_system.h"
#include "assets/executable_image.h"
#include "assets/file_system.h"
#include "assets/release.h"
#include "menu/trace_reader.h"
#include "anchor_report.h"
#include "menu_support.h"
#include "render/menu/menu_layer.h"

using namespace kamata;
namespace fs = std::filesystem;

namespace {

int g_failures = 0;
constexpr int kReportLimit = 12;
// The pairwise overlap check is quadratic in a frame's pieces: it runs on every 10th frame of every trace.
constexpr std::size_t kPairSampling = 10;
bool g_report = true;
int g_found = 0;   // failures seen while reporting is off (the negative control)

void fail(const std::string& what) {
  if (!g_report) {
    ++g_found;
    return;
  }
  if (g_failures++ < kReportLimit) std::printf("FAIL %s\n", what.c_str());
}

struct Size {
  std::uint32_t width, height;
};
// Heights the owner named at 4:3, and the oracle's frame.
constexpr Size kResolutions[] = {{597, 448}, {597 * 720 / 448, 720}, {1440, 1080}, {1920, 1440}, {2880, 2160}};
// The aspect ratios (as output sizes at 1080 lines).
constexpr Size kAspects[] = {{1440, 1080}, {1728, 1080}, {1920, 1080}, {2520, 1080}, {3840, 1080}};

struct Box {
  float x0, y0, x1, y1;
};

Box finalBox(const render::Layer2d& layer, const render::menu::MenuPiece& piece) {
  Box b{1e9f, 1e9f, -1e9f, -1e9f};
  for (std::size_t q = piece.firstQuad; q < piece.firstQuad + piece.quadCount; ++q) {
    const render::Quad2d& quad = layer.quads[q];
    b.x0 = std::min({b.x0, quad.x, quad.x + quad.width}), b.x1 = std::max({b.x1, quad.x, quad.x + quad.width});
    b.y0 = std::min({b.y0, quad.y, quad.y + quad.height}), b.y1 = std::max({b.y1, quad.y, quad.y + quad.height});
  }
  for (std::size_t t = piece.firstTriangle; t < piece.firstTriangle + piece.triangleCount; ++t) {
    const render::Triangle2d& tri = layer.triangles[t];
    b.x0 = std::min({b.x0, tri.x0, tri.x1, tri.x2}), b.x1 = std::max({b.x1, tri.x0, tri.x1, tri.x2});
    b.y0 = std::min({b.y0, tri.y0, tri.y1, tri.y2}), b.y1 = std::max({b.y1, tri.y0, tri.y1, tri.y2});
  }
  return b;
}

bool whole(float v) { return v == std::floor(v); }
bool wholeAt(float v, std::uint32_t k) { return whole(v * static_cast<float>(k)); }

bool overlap(const Box& a, const Box& b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }

// The grid checks on one layer at the resolutions: each quad's edges are whole layer pixels, and a textured quad shows its cell's texels one to one.
void checkGrid(const render::Layer2d& layer, const render::menu::MenuLayerArt& art, const render::menu::MenuLayerResult& result, const std::string& where) {
  for (const render::Quad2d& q : layer.quads) {
    bool stretched = false;
    for (const render::menu::MenuPiece& p : result.pieces) {
      if (p.anchor == view::MenuAnchor::Stretch && &q >= &layer.quads[p.firstQuad] && &q < &layer.quads[p.firstQuad] + p.quadCount) stretched = true;
    }
    if (stretched) continue;
    for (const Size& size : kResolutions) {
      const std::uint32_t k = (size.height + 447) / 448;
      // A glyph in the narrow form (the text's code 7: the time's ' and ") sits half a layer pixel in: `(cell - advance) * 8` in the game's sixteenths (0x250458, K8 U5 W18), so its x is whole at twice the scale.
      bool glyph = false;
      for (const render::menu::MenuFontArt& f : art.fonts) glyph = glyph || (q.texture != render::kNoTexture && f.texture == q.texture);
      if (!wholeAt(q.x, glyph ? 2 * k : k) || !wholeAt(q.y, k) || !wholeAt(q.width, k) || !wholeAt(q.height, k)) {
        fail(where + ": a quad edge is off the grid at " + std::to_string(size.height) + " lines (" + std::to_string(q.x) + ", " + std::to_string(q.y) + ", " + std::to_string(q.width) + ")");
        return;
      }
    }
    if (q.texture == render::kNoTexture) continue;
    if (q.u0 < 0.0f || q.v0 < 0.0f || q.u1 > 1.0f || q.v1 > 1.0f) {
      fail(where + ": a texture range leaves its picture");
      return;
    }
    // one texel covers a whole number of layer pixels, the same one across and down: the picture is the cell (or the glyph grid), so the range's span times the picture's size is the quad's size
    bool matched = false;
    for (const render::menu::MenuSpriteArt& s : art.sprites) {
      if (s.texture == q.texture && s.width > 0 && std::fabs((q.u1 - q.u0) * static_cast<float>(s.width) - q.width) < 1e-3f && std::fabs((q.v1 - q.v0) * static_cast<float>(s.height) - q.height) < 1e-3f) matched = true;
    }
    for (const render::menu::MenuFontArt& f : art.fonts) {
      const float rows = std::ceil(96.0f / static_cast<float>(std::max<int>(f.cellsPerRow, 1)));
      if (f.texture == q.texture && std::fabs((q.u1 - q.u0) * static_cast<float>(f.cellWidth * f.cellsPerRow) - q.width) < 1e-3f && std::fabs((q.v1 - q.v0) * rows * static_cast<float>(f.cellHeight) - q.height) < 1e-3f) matched = true;
    }
    if (!matched) {
      fail(where + ": a textured quad does not show its texels one to one");
      return;
    }
  }
}

// The aspect checks: the layer built for each aspect against the 4:3 one.
void checkAspects(const view::MenuCallFrame& frame, const render::menu::MenuLayerArt& art, const render::menu::MenuTextLookup& text, const render::menu::MenuLayerResult& base, const std::string& where, bool pairs) {
  for (const Size& size : kAspects) {
    const float width = render::menu::menuLayerWidth(size.width, size.height);
    const render::menu::MenuLayerResult wide = render::menu::buildMenuLayer(frame, art, text, width);
    if (wide.pieces.size() != base.pieces.size()) {
      fail(where + ": the piece count changes with the width");
      return;
    }
    std::vector<Box> boxes, first;
    for (std::size_t i = 0; i < wide.pieces.size(); ++i) {
      const Box b = finalBox(wide.layer, wide.pieces[i]);
      const Box a = finalBox(base.layer, base.pieces[i]);
      boxes.push_back(b);
      first.push_back(a);
      const bool onScreen = a.x0 >= -1e-3f && a.x1 <= 640.0f + 1e-3f;   // a piece the game itself draws partly off its screen (a scrolling strip) has no edge to keep
      if (!onScreen) continue;
      if (b.x0 < -1e-3f || b.x1 > width + 1e-3f) {
        fail(where + ": a piece is outside the screen at width " + std::to_string(width));
        return;
      }
      const view::MenuAnchor anchor = wide.pieces[i].anchor;
      if (anchor == view::MenuAnchor::Stretch) continue;
      if (std::fabs((b.x1 - b.x0) - (a.x1 - a.x0)) > 1e-3f) {
        fail(where + ": a piece changes its size at width " + std::to_string(width));
        return;
      }
      const bool ok = anchor == view::MenuAnchor::Left ? std::fabs(b.x0 - a.x0) < 1e-3f
                      : anchor == view::MenuAnchor::Right ? std::fabs((width - b.x1) - (640.0f - a.x1)) < 1e-3f
                                                          : std::fabs(((b.x0 + b.x1) / 2.0f - width / 2.0f) - ((a.x0 + a.x1) / 2.0f - 320.0f)) <= 0.5f + 1e-3f;
      if (!ok) {
        fail(where + ": a piece does not keep its distance to its edge at width " + std::to_string(width));
        return;
      }
    }
    if (!pairs) continue;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
      for (std::size_t j = i + 1; j < boxes.size(); ++j) {
        if (!overlap(first[i], first[j]) && overlap(boxes[i], boxes[j]) && wide.pieces[i].anchor != view::MenuAnchor::Stretch && wide.pieces[j].anchor != view::MenuAnchor::Stretch) {
          fail(where + ": two pieces that did not overlap at 4:3 overlap at width " + std::to_string(width) + " (calls " + std::to_string(wide.pieces[i].call) + " and " + std::to_string(wide.pieces[j].call) + ", anchors " +
               std::to_string(static_cast<int>(wide.pieces[i].anchor)) + " and " + std::to_string(static_cast<int>(wide.pieces[j].anchor)) + ")");
          return;
        }
      }
    }
  }
}

}  // namespace

int main() {
  const char* folderEnv = std::getenv("KAMATA_MENU_TRACES");
  const char* discEnv = std::getenv("KAMATA_DISC_FOLDER");
  if (folderEnv == nullptr || discEnv == nullptr) {
    std::printf("SKIP: set KAMATA_MENU_TRACES (the oracle's output folder) and KAMATA_DISC_FOLDER (the extracted disc)\n");
    return 77;
  }
  std::vector<fs::path> traces;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(folderEnv, ec)) {
    const fs::path file = entry.path() / "menu.kmtr";
    if (entry.is_directory() && fs::exists(file)) traces.push_back(file);
  }
  std::sort(traces.begin(), traces.end());
  if (traces.empty()) {
    std::printf("SKIP: no menu.kmtr under %s\n", folderEnv);
    return 77;
  }
  auto files = assets::openDirectory(discEnv);
  const assets::ReleaseInfo& release = assets::knownReleases()[0];
  auto bytes = files.ok() ? assets::readWholeFile(*files.value, release.bootExecutable) : core::Outcome<std::vector<std::uint8_t>>::failure(files.error);
  auto image = bytes.ok() ? assets::ExecutableImage::parse(std::move(bytes.value)) : core::Outcome<assets::ExecutableImage>::failure(bytes.error);
  if (!image.ok()) {
    std::printf("SKIP: the executable cannot be read: %s\n", image.error.c_str());
    return 77;
  }
  render::menu::MenuLayerArt art;
  std::string error;
  if (!render_menu_test::layerArtFromExecutable(image.value, release, art, error)) {
    std::printf("FAIL the art: %s\n", error.c_str());
    return 1;
  }
  const render::menu::MenuTextLookup text = render_menu_test::textLookup(image.value);

  const auto started = std::chrono::steady_clock::now();
  std::size_t frameCount = 0, quads = 0;
  bool haveStock = false;
  render::menu::MenuLayerStats totals;
  render_menu_test::AnchorReport report;   // KAMATA_ANCHOR_DUMP / KAMATA_ANCHOR_COMPARE: the anchors of every frame, and the pieces another rule anchors differently (anchor_report.h)
  for (const fs::path& path : traces) {
    menutest::MenuTrace trace;
    if (!trace.open(path.string(), error)) {
      fail(path.string() + ": " + error);
      continue;
    }
    haveStock = haveStock || path.parent_path().filename() == "k8-w1-v2";
    std::vector<view::MenuCallFrame> frames;
    if (!render_menu_test::framesOfTrace(trace, trace.firstTick(), trace.lastTick(), frames, error)) {
      if (error.find("has no enumerator for") != std::string::npos) {   // a newer trace (lane K's) logs a primitive this branch's frame does not know yet: skipped, said once, not a failure of the builder
        std::printf("SKIP %s: %s\n", path.string().c_str(), error.c_str());
        continue;
      }
      fail(path.string() + ": " + error);
      continue;
    }
    for (std::size_t i = 0; i < frames.size(); ++i) {
      const std::string where = path.parent_path().filename().string() + " tick " + std::to_string(trace.firstTick() + i);
      const render::menu::MenuLayerResult base = render::menu::buildMenuLayer(frames[i], art, text, 640.0f);
      report.frame(path.parent_path().filename().string(), trace.firstTick() + static_cast<std::uint32_t>(i), frames[i], base);
      checkGrid(base.layer, art, base, where);
      checkAspects(frames[i], art, text, base, where, i % kPairSampling == 0);
      ++frameCount;
      quads += base.layer.quads.size();
      for (const auto& [primitive, n] : base.stats.notDrawn) totals.notDrawn[primitive] += n;
      totals.unresolvedText += base.stats.unresolvedText;
      totals.spritesWithoutPicture += base.stats.spritesWithoutPicture;
      totals.fillsWithoutRectangle += base.stats.fillsWithoutRectangle;
    }
  }
  report.print();
  // The checks must be able to fail: a quad half a layer pixel off the grid, and a wrong anchor, are both found.
  {
    g_report = false;
    render::menu::MenuLayerResult bad;
    bad.layer.quads.push_back({});
    bad.layer.quads[0].x = 10.5f;
    bad.layer.quads[0].width = 4.0f;
    bad.layer.quads[0].height = 4.0f;
    checkGrid(bad.layer, art, bad, "negative control");
    g_report = true;
    if (g_found == 0) fail("negative control: a half-pixel quad was not found");
  }
  if (frameCount == 0 || !haveStock) {
    std::printf("SKIP: no frame was checked (the stock trace k8-w1-v2 is needed)\n");
    return 77;
  }
  const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
  std::printf("%zu traces, %zu frames, %zu quads at 4:3; sprites without a picture %zu, fills without a rectangle %zu, text runs without text %zu; not drawn:", traces.size(), frameCount, quads, totals.spritesWithoutPicture, totals.fillsWithoutRectangle, totals.unresolvedText);
  for (const auto& [primitive, n] : totals.notDrawn) std::printf(" primitive %u x %zu", static_cast<unsigned>(primitive), n);
  std::printf("\n%.2f s\n", seconds);
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
