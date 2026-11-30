// The menus' pieces do not jump mid-screen (K8 R4, D1448; test host_menu_anchor_scan). The game's menus run over the owner's recorded path (Start every 30 ticks, Right at 435: the path of walk W1, host tick = trace
// tick - 1090: main menu, new entry, status report, race mode, class and round, car select, course) through `MenuRun`, the real kit frames (with the class and round screen's model requests, which no oracle trace
// holds). Every tick's layer is built at the five aspect ratios (4:3, 16:10, 16:9, 21:9, 32:9) from the layers' memory (`MenuLayers::observe`, called by the screen each tick); a piece present in two consecutive ticks of
// one screen whose shift moves by more than the easing allows (`render::menu::kEaseStep` of the extra width), or that goes from stretched to placed, is a failure: on a wide layer it would jump by up to the layer's
// extra width in one tick. The scan must be able to fail: the negative control feeds it a piece that changes anchor at once, and one that eases. Needs the disc (KAMATA_DISC_FOLDER); skipped (77) without.
//
// The same menu setup then shows that the menus' art (every piece but the sprites and fonts) and page slots survive a change of the loaded list (playtest 5, the Grand Prix round list's course picture
// showing the font sheet's letters; until the test review of 2026-11-24 the test host_menu_layers_slots, which made a setup of its own). `MenuLayers::useMenuSlots` makes, for each sprite, the picture of each
// slot of the table `0x1E30798` (the backdrops' sections a page's sends upload); `MenuLayers::setLoaded` rebuilds the layers' art whenever the screen's loaded list changes (every car or picture load), and the
// rebuild once dropped the slots, so the round list drew whichever source was loaded last. The check notes the slots, changes the loaded list twice and compares. It must be able to fail: the pieces made before
// the change are the control (a rebuild that forgot one leaves it empty after). The ending's pieces (ending, endingCards, rollFonts) are made by a later setup this test does not run.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <variant>
#include <vector>

#include "host/control_script.h"
#include "host/menu_data.h"
#include "host/menu_layers.h"
#include "host/menu_run.h"
#include "host/menu_setup.h"
#include "host/options.h"
#include "render/menu/menu_layer.h"
#include "render/menu/menu_layer_art.h"
#include "render_menu/anchor_scan.h"
#include "ui/menu/machine/menu_machine.h"

namespace {

using namespace kamata;
namespace rt = render_menu_test;

int g_failures = 0;
constexpr int kReportLimit = 40;

#define CHECK(cond)                                                                    \
  do {                                                                                 \
    if (!(cond)) {                                                                     \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                      \
      ++g_failures;                                                                    \
    }                                                                                  \
  } while (0)

// The recorded path as presses: Start every 30 menus ticks, Right at 435 (NO at the save question).
std::vector<host::ScriptedPress> recordedPath(std::uint64_t until) {
  std::vector<host::ScriptedPress> presses;
  for (std::uint64_t tick = 30; tick <= until; tick += 30) presses.push_back({host::ScriptedButton::Start, tick});
  presses.push_back({host::ScriptedButton::Right, 435});
  return presses;
}

std::array<render::menu::MenuLayerResult, rt::kRatioCount> builtAtRatios(const host::MenuLayers& layers, const view::MenuCallFrame& frame) {
  std::array<render::menu::MenuLayerResult, rt::kRatioCount> out;
  for (std::size_t r = 0; r < rt::kRatioCount; ++r) out[r] = layers.build(frame, render::menu::menuLayerWidth(rt::kRatios[r].width, rt::kRatios[r].height));
  return out;
}

void report(const rt::AnchorScan& scan) {
  int shown = 0;
  for (const rt::Jump& jump : scan.jumps()) {
    if (shown++ >= kReportLimit) break;
    std::printf("FAIL %s: the piece of site 0x%llX index %llu moves its shift %.0f -> %.0f in one tick (its box %.0f to %.0f)\n", jump.where.c_str(), static_cast<unsigned long long>(jump.key >> 24),
                static_cast<unsigned long long>(jump.key & 0xFFFF), static_cast<double>(jump.fromShift), static_cast<double>(jump.toShift), static_cast<double>(jump.x0), static_cast<double>(jump.x1));
  }
}

// A one-piece layer per ratio whose shift is `fraction` of the extra width.
std::array<render::menu::MenuLayerResult, rt::kRatioCount> onePiece(float fraction) {
  std::array<render::menu::MenuLayerResult, rt::kRatioCount> out;
  for (std::size_t r = 0; r < rt::kRatioCount; ++r) {
    render::menu::MenuPiece piece;
    piece.key = 7;
    piece.fraction = fraction;
    out[r].pieces.push_back(piece);
    out[r].layer.width = render::menu::menuLayerWidth(rt::kRatios[r].width, rt::kRatios[r].height);
  }
  return out;
}

// The scan finds a piece that changes anchor at once, passes one that eases, and does not compare pieces of two screens.
void negativeControl() {
  rt::AnchorScan jumped;
  jumped.add(0, 7, onePiece(0.0f));
  jumped.add(1, 7, onePiece(0.5f));
  CHECK(jumped.jumps().size() == rt::kRatioCount - 1);   // at every ratio but 4:3, where no anchor shifts
  rt::AnchorScan eased;
  eased.add(0, 7, onePiece(0.0f));
  eased.add(1, 7, onePiece(render::menu::kEaseStep));
  CHECK(eased.jumps().empty() && eased.compared() == rt::kRatioCount - 1);
  rt::AnchorScan stretched;
  stretched.add(0, 7, onePiece(0.5f));
  stretched.add(1, 7, onePiece(-1.0f));
  CHECK(stretched.jumps().size() == rt::kRatioCount - 1);
  rt::AnchorScan other;
  other.add(0, 7, onePiece(0.0f));
  other.add(1, 8, onePiece(0.5f));   // another screen: not the same piece
  CHECK(other.jumps().empty() && other.compared() == 0);
}

// What `setLoaded` must leave alone: every piece of the art but the sprites and fonts (the loaded list changes only which source each of those draws from).
void checkSlotsKept(host::MenuLayers& layers) {
  struct Kept {
    std::vector<std::array<render::TextureId, render::menu::kMenuSlots>> slots;
    render::TextureId lattice, band;
    std::size_t letterColours, modelMeshes, raceSprites, rollFonts;
    const render::menu::MenuCourseCardArt* courseCard;
    bool operator==(const Kept&) const = default;
  };
  const auto keptOf = [&] {
    const render::menu::MenuLayerArt& a = layers.art();
    return Kept{a.backdropSlots, a.lattice.texture, a.modePictures.textures.empty() ? render::kNoTexture : a.modePictures.textures.front(), a.letters.colours.size(), a.models.meshes.size(), a.race.boxPlates.size(), a.rollFonts.size(), a.courseCard};
  };
  const Kept before = keptOf();
  std::size_t named = 0;
  for (const auto& slots : before.slots)
    for (const render::TextureId id : slots) named += id != render::kNoTexture ? 1 : 0;
  CHECK(before.slots.size() > 0x29);   // a row for every sprite, the round list's time-of-day sprite (0x29) among them
  CHECK(named > 0);                    // the backdrops' sections are some sprite's pictures
  CHECK(before.lattice != render::kNoTexture && before.letterColours > 0 && before.modelMeshes > 0 && before.band != render::kNoTexture && before.raceSprites > 0 && before.courseCard != nullptr);   // the controls: pieces were made, so equality below means something
  const std::size_t sprites = layers.art().sprites.size();
  layers.setLoaded({681, 682}, 1);   // a load that changes the list
  CHECK(keptOf() == before && layers.art().sprites.size() == sprites);
  layers.setLoaded({}, 2);           // and the list emptied (a race's leave)
  CHECK(keptOf() == before && layers.art().sprites.size() == sprites);
  std::printf("host menu layers slots: %zu slots named\n", named);
}

int run() {
  const char* disc = std::getenv("KAMATA_DISC_FOLDER");
  if (disc == nullptr) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER (the extracted disc)\n");
    return 77;
  }
  auto made = host::makeMenuSetup(host::RaceOptions{}, disc, "");
  if (!made.ok()) {
    std::printf("SKIP: the menus' data cannot be read: %s\n", made.error.c_str());
    return 77;
  }
  host::MenuSetup& setup = *made.value;
  host::MenuRun menus({.tables = *setup.data->tables,
                       .layers = setup.data->layers.get(),
                       .colours = setup.data->art.colours.words,
                       .record = setup.record,
                       .quiet = true,
                       .store = setup.store.get(),
                       .textBank = setup.data->textBank.get()});
  constexpr std::uint64_t kLastTick = 2400;
  const std::vector<host::ScriptedPress> presses = recordedPath(kLastTick);
  rt::AnchorScan scan;
  std::size_t modelPieces = 0;
  for (std::uint64_t tick = 0; tick <= kLastTick; ++tick) {
    const auto& block = menus.screen().state().block;
    const std::uint32_t screen = block[ui::menu::word::kGroup] << 16 | block[ui::menu::word::kScreen];   // before the step, as the screen labels its frame: the step may enter another screen
    if (menus.step(host::scriptedControls(presses, tick))) break;
    const host::ScreenPicture picture = menus.screen().picture();
    const host::MenuScenePicture& scene = *std::get<const host::MenuScenePicture*>(picture);
    const auto built = builtAtRatios(*scene.layers, *scene.frame);
    for (const render::menu::MenuPiece& piece : built[0].pieces) {
      if (piece.key >= render::menu::kMenuModelKeyBase) ++modelPieces;
    }
    scan.add(tick, screen, built);
  }
  std::printf("host_menu_anchor_scan: %zu ticks, %zu piece comparisons at %zu ratios, %zu model pieces seen, the largest shift change of a piece in a tick %.0f layer pixels, %zu jumps\n", scan.ticks(), scan.compared(),
              rt::kRatioCount, modelPieces, static_cast<double>(scan.largestStep()), scan.jumps().size());
  report(scan);
  CHECK(scan.ticks() > 1000);   // the path ran to its car select and course
  CHECK(modelPieces > 0);       // the class and round screen's ring and dots were in the scan
  CHECK(scan.jumps().empty());
  // The page slots across a change of the loaded list, on the setup the scan ran (its layers as the scan left them).
  checkSlotsKept(*setup.data->layers);
  return 0;
}

}  // namespace

int main() {
  negativeControl();
  if (g_failures != 0) return 1;
  const int code = run();
  if (code != 0) return code;
  return g_failures == 0 ? 0 : 1;
}
