// The game's ending in the host (K8, docs/status/k8/ending.md): `host::GameEnding` over the menus' own state, entered from the menus as the flow's `Ending` edge does. What it shows:
//   - the set-up runs four ticks (clear, the file read of entry 900 in one poll here, the music, ready and go) and starts the ending's track 0x17;
//   - the staff roll runs its 14,675 ticks to its table's end record and the screen is done (the flow then leads back to the menus), the music stopped at its tick 0x3714;
//   - every tick of the staff roll makes a frame whose layer leaves no text unresolved (the roll's 209 lines are the executable's strings) and draws the pack's pictures; the text calls of font 0x76 that are not
//     drawn are printed (its picture is the pack's section 0x39, not read yet: docs/status/k8/ending.md 5);
//   - Start in the staff roll ends it on that tick, and the next entry starts the set-up again (a second ending of the same session).
// The walk W41 proves the screens' calls and words against the oracle; this proves the host's wiring. Skipped, never passed, without the disc (exit 77). No window, no device.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <set>
#include <span>

#include "check.h"
#include "flow/screen.h"
#include "host/game_ending.h"
#include "host/menu_flow_screen.h"
#include "assets/menu/ending_art.h"
#include "host/ending_picture_fill.h"
#include "view/ending_helpers.h"
#include "host/menu_sound.h"
#include "host/menu_layers.h"
#include "host/menu_run.h"
#include "host/menu_services.h"
#include "host/menu_setup.h"
#include "host/prepared_race.h"
#include "render/menu/menu_layer.h"

int g_failures = 0;

using namespace kamata;

namespace {

class Controls final : public host::RaceControls {
 public:
  const std::optional<host::ControlState>& controls() const override { return now; }
  std::optional<host::ControlState> now;
};

constexpr std::uint32_t kSetup = 0x60003, kStaffRoll = 0x60004;
constexpr std::uint64_t kSetupTicks = 4, kStaffRollTicks = 14675;   // the host's file read is done at its first poll (the oracle's took two: five set-up ticks there)
constexpr std::uint16_t kStart = 0x800;
constexpr std::size_t kPictureSections = 74;          // the sections the USA table names

}  // namespace

int main() {
  {   // The menus' loader the runner polls after the ending: 92 busy answers, the 93rd done (the oracle's ticks 20411 to 20503); with no reload, done at once; a second wait after the first.
    host::HostMenuServices services;
    constexpr std::int32_t kMode = 0;
    const auto poll = [&] { return services.loader(0x282924, ui::menu::LoaderFn::MenusLoad, std::span<const std::int32_t>(&kMode, 1)); };
    CHECK(poll() == 1);
    services.reloadMenusAfterEnding();
    std::uint32_t busy = 0;
    while (poll() != 1 && busy < 1000) ++busy;
    CHECK(busy == 92);
    CHECK(poll() == 1);
  }
  host::RaceOptions options;
  options.threads = 8;
  if (host::discPath(options).empty()) {
    std::printf("no disc: skipped\n");
    return g_failures != 0 ? 1 : 77;
  }
  auto made = host::makeMenuSetup(options, host::discPath(options), "");
  CHECK(made.ok());
  if (!made.ok()) return 1;
  host::MenuSetup& setup = *made.value;
  auto sound = host::makeMenuSound(host::discPath(options));
  CHECK(sound.ok());
  if (!sound.ok()) return 1;
  CHECK(!sound.value->hasTrack(view::ending_helpers::kEndingTrack));   // the ending's track is read when the ending starts, not with the menus
  Controls controls;
  host::MenuFlowScreen menus({.tables = *setup.data->tables, .layers = setup.data->layers.get(), .colours = setup.data->art.colours.words, .record = career::Record{}, .controls = &controls, .quiet = true, .sound = sound.value.get(), .readEntry = load::archiveEntryReader(*setup.data->game)});
  core::LibraryRandomStream random{1};
  std::uint64_t tick = 0;
  flow::ScreenContext context{random, flow::ScreenExit::Menus, tick};
  menus.step({}, context);   // the menus' first tick

  host::GameEnding ending(true);
  CHECK(ending.step({}, context) == flow::ScreenStatus::Done);   // before the menus are attached: nothing to step over
  ending.attach(&menus, setup.data->layers.get());

  // The whole ending, entered from the menus.
  context.entered = flow::ScreenExit::Ending;
  tick += 2;
  std::uint64_t cardsMissing = 0, directNotDrawn = 0, scaleQuads = 0;
  std::set<std::uint32_t> packets;   // the helpers the sampled ticks call
  std::uint64_t setupTicks = 0, rollTicks = 0, unresolved = 0, textQuads = 0, pictureQuads = 0, textNotDrawn = 0, picturesMissing = 0;
  std::int32_t trackAfterSetup = -2;
  flow::ScreenStatus status = flow::ScreenStatus::Running;
  const host::EndingPictureFill& fill = *setup.data->endingPictures;
  host::EndingSlots slots(fill);
  std::uint64_t fillWrites = 0;
  while (status == flow::ScreenStatus::Running && setupTicks + rollTicks < 20000) {
    context.tick = ++tick;
    const std::uint32_t handler = setupTicks == 0 ? kSetup : ending.handler();
    status = ending.step({}, context);
    if (handler == kSetup) {
      ++setupTicks;
      if (ending.handler() == kStaffRoll) trackAfterSetup = sound.value->musicQuery();   // the sound the menus run with holds the stream
    } else {
      ++rollTicks;
      if (rollTicks % 97 == 1) {   // a sample of the roll's ticks, through the menus' conversion
        fillWrites += slots.sync(menus.frame()).size();   // the late fill the window and the shots make before the draw: GPU-free here
        const render::menu::MenuLayerResult built = setup.data->layers->build(menus.frame(), 640.0f);
        unresolved += built.stats.unresolvedText + built.stats.glyphsOutOfRange;
        const auto text = built.stats.notDrawn.find(static_cast<std::uint8_t>(view::MenuPrimitive::Text));
        if (text != built.stats.notDrawn.end()) textNotDrawn += text->second;
        picturesMissing += built.stats.endingPicturesMissing;
        cardsMissing += built.stats.endingCardsMissing;
        for (const view::MenuCall& c : menus.frame().calls)
          if (c.primitive == view::MenuPrimitive::DirectPacket) packets.insert(c.ints[0]);
        for (const auto& [primitive, count] : built.stats.notDrawn)
          if (primitive == static_cast<std::uint8_t>(view::MenuPrimitive::DirectPacket)) directNotDrawn += count;
        for (const render::Quad2d& q : built.layer.quads)
          if (q.blend == render::Blend2d::Scale) ++scaleQuads;   // the glow's grid and the beams' brightening
        textQuads += built.layer.quads.size();
        for (const render::Quad2d& q : built.layer.quads)
          if (q.blend == render::Blend2d::Additive && q.filter == render::Filter2d::Linear && q.texture != render::kNoTexture) ++pictureQuads;   // a picture of the pack (the names are added too, point-sampled)
      }
    }
  }
  std::printf("host_game_ending: set-up %llu ticks, staff roll %llu ticks, track after the set-up %d, %llu quads in the sampled ticks (%llu of pictures), %llu texts unresolved\n",
              static_cast<unsigned long long>(setupTicks), static_cast<unsigned long long>(rollTicks), trackAfterSetup, static_cast<unsigned long long>(textQuads), static_cast<unsigned long long>(pictureQuads),
              static_cast<unsigned long long>(unresolved));
  std::printf("host_game_ending: %llu text calls not drawn in the sampled ticks, %llu picture draws missing their picture\n", static_cast<unsigned long long>(textNotDrawn),
              static_cast<unsigned long long>(picturesMissing));
  std::printf("host_game_ending: %llu card draws missing their picture, %llu direct packets not drawn, %llu Scale quads\n", static_cast<unsigned long long>(cardsMissing), static_cast<unsigned long long>(directNotDrawn),
              static_cast<unsigned long long>(scaleQuads));
  for (const std::uint32_t p : packets) std::printf("host_game_ending: helper %X\n", static_cast<unsigned>(p));
  CHECK(pictureQuads > 0 && picturesMissing == 0);
  CHECK(cardsMissing == 0 && directNotDrawn == 0 && scaleQuads > 0);   // the cards, ticker, glow and beams all draw
  CHECK(textNotDrawn == 0);   // every name draws from the ending's own letters (texture 0x39)

  // The art read once: the table's sections each read from the one unpacked pack, and the slots' sheet size holds the pictures' draw sizes.
  auto art = assets::readEndingArt(*setup.data->game, setup.data->image);
  CHECK(art.ok());
  if (!art.ok()) std::printf("host_game_ending: %s\n", art.error.c_str());
  if (art.ok()) {
    // The two texture words read off the code's instructions (`CodeConstants::readWide`) are the values the code builds (read in the decompile of `0x246660` and `0x246C88`).
    CHECK(art.value.cards.crewTexture == 0x2003740529425B00ull && art.value.cards.tickerTexture == 0x20037425A5425B00ull);
    const assets::EndingPictureTable& table = art.value.pictures;
    std::uint32_t widest = 0, tallest = 0;
    std::size_t read = 0;
    for (const std::uint32_t section : table.sections) {
      const auto picture = assets::readEndingPicture(art.value.pack, section);
      if (!picture.ok()) continue;
      ++read;
      widest = std::max(widest, picture.value.sheet.width);
      tallest = std::max(tallest, picture.value.sheet.height);
      CHECK(picture.value.sheet.width >= 304 && picture.value.sheet.height >= 40);
    }
    std::printf("host_game_ending: the table names %zu sections, %zu read; records up to %ux%u, sheets up to %ux%u; the slots are %ux%u\n", table.sections.size(), read, table.maxWidth, table.maxHeight, widest, tallest,
                fill.width(), fill.height());
    CHECK(table.sections.size() == kPictureSections && read == kPictureSections);
    CHECK(table.maxWidth > 0 && table.maxHeight > 0 && fill.width() == table.maxWidth && fill.height() == table.maxHeight);
    for (const auto& [name, picture] : {std::pair{"cards", &art.value.textures.cards}, std::pair{"roll", &art.value.textures.roll}}) {
      std::printf("host_game_ending: texture %s %ux%u, %zu cells:", name, picture->sheet.width, picture->sheet.height, picture->cells.size());
      for (const assets::PackedCell& c : picture->cells) std::printf(" [block %u pal %u at %u,%u %ux%u]", c.block, c.paletteBlock, c.x, c.y, c.width, c.height);
      std::printf("\n");
    }
  }
  std::printf("host_game_ending: the late fill wrote %llu slot sheets (%llu failed); the sound has track 0x17: %d\n", static_cast<unsigned long long>(fillWrites), static_cast<unsigned long long>(slots.failures()),
              sound.value->hasTrack(view::ending_helpers::kEndingTrack) ? 1 : 0);
  CHECK(fillWrites > 3 && slots.failures() == 0);   // more pictures than slots passed through the three slots
  CHECK(sound.value->hasTrack(view::ending_helpers::kEndingTrack));
  {   // what the track costs the tick that reads it (the entry's read and unpack)
    const auto began = std::chrono::steady_clock::now();
    const auto track = setup.data->game->archive().readUnpacked(view::ending_helpers::kEndingTrack - 1);
    std::printf("host_game_ending: track 0x17's entry: %zu bytes read in %.1f ms\n", track.ok() ? track.value.size() : std::size_t{0}, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
  }

  // The menus' own driver (`MenuRun`, the shot's) with `--screen ending_setup`: the first tick leaves for the ending, whose picture is shown while it runs, and the menus come back after it.
  {
    host::MenuRun run({.tables = *setup.data->tables, .layers = setup.data->layers.get(), .colours = setup.data->art.colours.words, .record = career::Record{}, .screen = "ending_setup", .quiet = true});
    bool ended = false;
    std::uint64_t endingShown = 0;
    for (std::uint64_t t = 0; t < 1 + kSetupTicks + kStaffRollTicks + 5 && !ended; ++t) {
      ended = run.step(std::nullopt);
      if (std::get<const host::MenuScenePicture*>(run.picture()) != std::get<const host::MenuScenePicture*>(run.screen().picture())) ++endingShown;
    }
    std::printf("host_game_ending: MenuRun showed the ending for %llu ticks\n", static_cast<unsigned long long>(endingShown));
    CHECK(!ended && endingShown == kSetupTicks + kStaffRollTicks);   // from the menus' exit tick (the ending's empty picture) to the staff roll's last tick but one (its last hands the picture back)
  }
  CHECK(status == flow::ScreenStatus::Done && ending.exit() == flow::ScreenExit::Next);
  CHECK(setupTicks == kSetupTicks && rollTicks == kStaffRollTicks);
  CHECK(trackAfterSetup == 0x17);
  CHECK(sound.value->musicQuery() == -1);   // stopped at 0x3714 and again on the way out
  CHECK(unresolved == 0 && textQuads > 0);

  // A second entry (a gap in the ticks): the set-up again; Start in the staff roll ends it on that tick.
  tick += 10;
  std::uint64_t ticks = 0;
  status = flow::ScreenStatus::Running;
  while (status == flow::ScreenStatus::Running && ticks < 200) {
    context.tick = ++tick;
    ++ticks;
    flow::ScreenInput input;
    if (ticks == 100) input.pads[0].pressed = kStart;
    status = ending.step(input, context);
  }
  CHECK(status == flow::ScreenStatus::Done && ticks == 100);
  return g_failures == 0 ? 0 : 1;
}
