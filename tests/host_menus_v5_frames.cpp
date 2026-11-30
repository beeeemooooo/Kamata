// K8 menus V5 (D1334, docs/status/k8/menus-v5.md): Kamata's picture of a menu screen at a walk's tick, to be set against the oracle's frame dump of the same tick (tools/study/k8/menus_v5_gate.py).
//
// The frame is the port's own: the walk's row (tests/menu/walks, the same machine, trace state, pads and tables `menu_walk` runs and proves call by call against the oracle) is run to the listed ticks, and
// the frame the machine made at each is drawn through the host's own picture path (`MenuLayers` over the disc's art, the scene painter, the mode band and ending pictures: `live::MenuShotRig`, what
// `--menus --shot` draws). The oracle's trace gives only what the host's services would give a screen that ran from the start: the archive entries the screen had loaded by then.
//
//   kamata_menus_v5_frames --list sample.tsv --out <folder> [--size 597x448] [--only ID] [--sprite N]   (--sprite: print the sprite's pictures and the entries the screen had loaded, for a wrong-picture hunt)
//
// sample.tsv: one row per line, tab separated, `#` comments: `id  walk  row  tick  [more columns, ignored]`. The picture of a row is `<folder>/<id>.png`. A row of the same walk and walk row is run once for all its ticks.
// Needs KAMATA_MENU_TRACES (the traces), the disc (KAMATA_DISC_FOLDER / KAMATA_DISC_CHD) and a GPU; exit 77 (skipped) without them, 1 when a picture could not be made.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "core/png_writer.h"
#include "host/live/ending_picture_writer.h"
#include "host/live/menu_shot_rig.h"
#include "host/live/mode_band_pictures.h"
#include "host/menu_setup.h"
#include "host/options.h"
#include "host/prepared_race.h"
#include "menu/exe_image.h"
#include "menu/trace_reader.h"
#include "menu/walk_run.h"
#include "menu/walk_table.h"
#include "menu_support.h"

#ifndef KAMATA_MENU_WALKS_DIR
#define KAMATA_MENU_WALKS_DIR "tests/menu/walks"
#endif

using namespace kamata;

namespace {

struct Item {
  std::string id, walk, row;
  std::uint32_t tick = 0;
};

bool readList(const std::string& path, std::vector<Item>& items) {
  std::ifstream in(path);
  if (!in) return false;
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> cells;
    std::stringstream ss(line);
    std::string cell;
    while (std::getline(ss, cell, '\t')) cells.push_back(cell);
    if (cells.size() < 4) continue;
    items.push_back({cells[0], cells[1], cells[2], static_cast<std::uint32_t>(std::strtoul(cells[3].c_str(), nullptr, 10))});
  }
  return true;
}

int fail(const std::string& why) {
  std::fprintf(stderr, "kamata_menus_v5_frames: %s\n", why.c_str());
  return 1;
}

}  // namespace

int main(int argc, char** argv) {
  std::string list, outDir, only;
  int explainSprite = -1;
  host::RaceOptions options;
  options.width = 597;
  options.height = 448;
  options.threads = 8;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--list" && i + 1 < argc) list = argv[++i];
    else if (a == "--out" && i + 1 < argc) outDir = argv[++i];
    else if (a == "--only" && i + 1 < argc) only = argv[++i];
    else if (a == "--sprite" && i + 1 < argc) explainSprite = std::atoi(argv[++i]);
    else if (a == "--size" && i + 1 < argc) {
      unsigned w = 0, h = 0;
      if (std::sscanf(argv[++i], "%ux%u", &w, &h) != 2 || w == 0 || h == 0) return fail("--size wants WxH");
      options.width = w;
      options.height = h;
    } else return fail("unknown argument " + a);
  }
  if (list.empty() || outDir.empty()) return fail("usage: --list sample.tsv --out folder [--size WxH] [--only ID]");
  const char* traces = std::getenv("KAMATA_MENU_TRACES");
  if (traces == nullptr || host::discPath(options).empty()) {
    std::printf("menus_v5_frames: SKIPPED, KAMATA_MENU_TRACES or the disc is not set\n");
    return 77;
  }
  const std::string exePath = menutest::ExeImage::pathFromEnvironment();
  if (exePath.empty()) {
    std::printf("menus_v5_frames: SKIPPED, no executable (KAMATA_DISC_FOLDER)\n");
    return 77;
  }
  std::vector<Item> items;
  if (!readList(list, items)) return fail("cannot read " + list);
  items.erase(std::remove_if(items.begin(), items.end(), [&](const Item& item) { return !only.empty() && item.id != only; }), items.end());
  std::filesystem::create_directories(outDir);
  std::string error;
  menutest::ExeImage exe;
  if (!exe.open(exePath, error)) return fail(error);

  auto made = host::makeMenuSetup(options, host::discPath(options), "");
  if (!made.ok()) return fail(made.error);
  host::MenuData& data = *made.value->data;
  auto rig = host::live::MenuShotRig::make(options, data, true, true);
  if (!rig.ok()) {
    std::printf("menus_v5_frames: SKIPPED, %s\n", rig.error.c_str());
    return rig.error.find("no graphics device:") != std::string::npos ? 77 : 1;
  }
  std::optional<host::live::ModeBandPictures> band;
  std::optional<host::live::EndingPictureWriter> ending;
  if (data.band) band.emplace(*rig.value->recorder, *data.band);
  if (data.endingPictures) ending.emplace(*rig.value->recorder, *data.endingPictures);

  // The rows by (walk, walk row): one run over each one's ticks.
  std::map<std::pair<std::string, std::string>, std::vector<const Item*>> groups;
  for (const Item& item : items) groups[{item.walk, item.row}].push_back(&item);
  int failures = 0, made_ = 0;
  std::uint64_t layersVersion = 0;   // the list's version `MenuLayers::setLoaded` is given: one more for every list
  for (const auto& [key, group] : groups) {
    menutest::WalkFile walk;
    if (!menutest::loadWalkTable(KAMATA_MENU_WALKS_DIR, key.first, walk, error)) { std::fprintf(stderr, "%s: %s\n", key.first.c_str(), error.c_str()); ++failures; continue; }
    const auto row = std::find_if(walk.rows.begin(), walk.rows.end(), [&](const menutest::WalkRow& r) { return r.screen == key.second; });
    if (row == walk.rows.end()) { std::fprintf(stderr, "%s has no row %s\n", key.first.c_str(), key.second.c_str()); ++failures; continue; }
    menutest::MenuTrace trace;
    if (!trace.open(std::string(traces) + "/" + walk.trace, error)) { std::fprintf(stderr, "%s: %s\n", walk.trace.c_str(), error.c_str()); ++failures; continue; }
    menutest::RunOptions run;
    std::string skipWhy;
    if (!menutest::optionsOfRow(*row, run, skipWhy)) { std::fprintf(stderr, "%s %s: SKIPPED, %s\n", key.first.c_str(), key.second.c_str(), skipWhy.c_str()); ++failures; continue; }
    std::map<std::uint32_t, const Item*> wanted;
    for (const Item* item : group) wanted[item->tick] = item;
    run.to = std::min(run.to, wanted.rbegin()->first);
    if (wanted.begin()->first < run.from || wanted.rbegin()->first > row->to) { std::fprintf(stderr, "%s %s: a tick is outside the row %u..%u\n", key.first.c_str(), key.second.c_str(), row->from, row->to); ++failures; continue; }
    if (data.figure) run.silhouetteFrames = data.figure->frames();
    {   // each row is its own run of the menus: nothing loaded, nothing sent yet
      data.layers->setLoaded({}, ++layersVersion);
    }
    std::size_t loadedCount = 0;
    run.onFrame = [&](std::uint32_t counter, const view::MenuCallFrame& frame, std::uint32_t screenKey) {
      host::MenuLayers& layers = *data.layers;
      const auto at = wanted.find(counter);
      if (at != wanted.end()) {
        std::vector<std::uint32_t> loaded;
        std::string why;
        if (!render_menu_test::loadedEntriesOfTrace(trace, counter, loaded, why)) { std::fprintf(stderr, "%s: %s\n", at->second->id.c_str(), why.c_str()); ++failures; }
        layers.setLoaded(loaded, ++layersVersion);
        loadedCount = loaded.size();
        if (explainSprite >= 0 && static_cast<std::size_t>(explainSprite) < data.art.sprites.size()) {   // --sprite N: which pictures the sprite has and which entries the screen had loaded
          std::printf("%s: loaded entries:", at->second->id.c_str());
          for (const std::uint32_t e : loaded) std::printf(" %u", e);
          std::printf("\n  sprite %d pictures (source entry/section, sheet):", explainSprite);
          for (const assets::MenuPicture& p : data.art.sprites[static_cast<std::size_t>(explainSprite)].pictures)
            std::printf(" (%u/%d, %d)", data.art.sources[static_cast<std::size_t>(p.source)].entry, data.art.sources[static_cast<std::size_t>(p.source)].section, p.sheet);
          std::printf("\n  the layers draw texture %x (sheet = texture - %x)\n", static_cast<unsigned>(layers.art().sprites[static_cast<std::size_t>(explainSprite)].texture), static_cast<unsigned>(render::kFirstHudTexture));
          for (const assets::MenuPicture& p : data.art.sprites[static_cast<std::size_t>(explainSprite)].pictures) {   // each picture as a PNG beside the shots
            const assets::RgbaSheet& sheet = data.art.sheets[static_cast<std::size_t>(p.sheet)];
            const std::string name = (std::filesystem::path(outDir) / ("sprite-" + std::to_string(explainSprite) + "-sheet-" + std::to_string(p.sheet) + ".png")).string();
            if (!core::writePng(name, sheet.width, sheet.height, sheet.rgba).ok()) std::printf("  cannot write %s\n", name.c_str());
          }
        }
      }
      layers.observe(frame, screenKey);   // every tick: the anchors' easing starts from the tick before
      if (at == wanted.end()) return;
      host::MenuScenePicture picture;
      picture.frame = &frame;
      picture.layers = data.layers.get();
      if (band) band->sync(frame);
      if (ending) ending->sync(frame);
      const std::string path = (std::filesystem::path(outDir) / (at->second->id + ".png")).string();
      // The second picture of the same frame: a scene's set is built for the first and in place for the second.
      for (int pass = 0; pass < 2; ++pass) {
        const auto shot = rig.value->shoot(picture, path);
        if (!shot.ok()) { std::fprintf(stderr, "%s: %s\n", at->second->id.c_str(), shot.error.c_str()); ++failures; return; }
        if (pass == 1) std::printf("%s %s %s tick %u: %s (screen %x, %zu calls, %zu scene requests, %zu entries loaded)\n", at->second->id.c_str(), key.first.c_str(), key.second.c_str(), counter, path.c_str(), screenKey, frame.calls.size(), frame.scenes.size(), loadedCount);
      }
      ++made_;
    };
    const menutest::RowResult result = menutest::runRow(trace, exe, walk, run);
    if (!result.passed) std::printf("note: %s %s: the walk row did not pass over %u..%u (%s); frames up to the failing tick are the port's own\n", key.first.c_str(), key.second.c_str(), run.from, run.to, result.message.c_str());
  }
  std::printf("menus_v5_frames: %d pictures made, %d failures\n", made_, failures);
  return failures == 0 && made_ > 0 ? 0 : 1;
}
