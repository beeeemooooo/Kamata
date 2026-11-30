// K10 (docs/status/k10/retire.md): the pause's retire page (0x25CCC0 state 3) and its leave (state 4) over made-up words, from the game's code.
//  1. The choice's arrows (0x25ED84 to 0x25EF1C): three passes (2, 1, 0), each a direct packet of kind 0x8003 and a `RaceTriangle` request of the same site that the builder draws; the vertices are the table at
//     0x32BF10 (and the frame's two more words, 12 and 0) about the cursor's row, 0x14 a row down, and the passes swing 0x14 apart every 60 ticks; pass 2 is the dark inner arrow (no red, green or blue).
//  2. QUIT GP's leave: the pause hands the block state 0x11 and `0x1E30870` = 1 to the menus (0x25F270 to 0x25F2B4), and the Grand Prix runner's state 0x11 (0x2828F0 to 0x2829DC) enters the main menu
//     (screen 4, group 2), the music on track 4.
#include <array>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/ext/prelude.h"
#include "ui/menu/machine/menu_machine.h"
#include "ui/menu/screens/pause_game/pause_game.h"
#include "view/menu_scene_kinds.h"

int g_failures = 0;

namespace {

using namespace kamata::ui::menu;
using kamata::view::MenuCall;
using kamata::view::MenuPrimitive;
using kamata::view::MenuSceneRequest;
namespace tri = kamata::view::race_triangle_word;

class Fake : public MenuServices {
 public:
  std::int32_t sound(Site, SoundFn fn, std::span<const std::int32_t> args) override {
    if (fn == SoundFn::MusicStart && !args.empty()) started.push_back(args[0]);
    return fn == SoundFn::MusicQuery ? playing : 0;
  }
  std::uint32_t random(Site) override { return 0; }
  std::int32_t loader(Site, LoaderFn, std::span<const std::int32_t>) override { return 1; }
  std::vector<std::int32_t> started;
  std::int32_t playing = 0;
};

// The executable's image as the page reads it: a made-up arrow table at 0x32BF10 (16 words: per pass, three (x, y) pairs), every other address 0.
constexpr std::array<std::int32_t, 16> kMadeUpArrows = {1, -5, 3, 5, 15, 0, 1, -5, 3, 5, 15, 0, 2, -3, 4, 3};
class Image : public kamata::ui::menu::kit::ext::exe::ExeReader {
 public:
  std::uint8_t byte(std::uint32_t) const override { return 0; }
  std::uint16_t half(std::uint32_t) const override { return 0; }
  std::uint32_t word(std::uint32_t address) const override {
    const std::uint32_t i = (address - 0x32BF10u) / 4;
    return address >= 0x32BF10u && (address & 3u) == 0 && i < kMadeUpArrows.size() ? static_cast<std::uint32_t>(kMadeUpArrows[i]) : 0u;
  }
  float real(std::uint32_t) const override { return 0.0f; }
};

struct Rig {
  Rig() {
    exe.image = &image;
    tables.exe = &exe;
  }
  Image image;
  kamata::ui::menu::kit::ext::exe::ExeTables exe;
  Fake services;
  KitTables tables;
  CallRecorder recorder;
  kamata::career::Record record{};
  kamata::view::MenuCallFrame frame;
  MenuState state = makeMenuStart();
  MenuPads pads;
  MenuContext context{frame, services, tables, recorder, record};
  MenuResult step(const char* name) {
    frame.clear();
    recorder.reset();
    MenuKit kit(state, pads, context);
    const std::size_t row = static_cast<std::size_t>(findScreenByName(name));
    return screenRegistry()[row].step(kit, row);
  }
  std::uint32_t* pause() { return state.screen[static_cast<std::size_t>(findScreenByName("pause_game"))].data(); }
};

std::int32_t at(const MenuSceneRequest& r, std::size_t word) { return static_cast<std::int32_t>(r.words[word]); }

// The retire page at counter `counter` with the cursor on `cursor` (0 RETRY, 1 QUIT GP), the Grand Prix with chances left: its triangle requests, in the order made.
std::vector<MenuSceneRequest> arrowsAt(std::uint32_t counter, std::uint32_t cursor, std::size_t& packets) {
  Rig r;
  r.state.outside[pause_game::kOutsideMode] = 0;
  r.state.kit.colours[0xE3] = 0x80C0A060u;
  r.pause()[pause_game::kState] = pause_game::kStateRetirePage;
  r.pause()[pause_game::kCounter] = counter;
  r.pause()[pause_game::kCursor] = cursor;
  r.pause()[pause_game::kTimer] = 0x1E;
  r.step("pause_game");
  std::vector<MenuSceneRequest> out;
  for (const MenuSceneRequest& s : r.frame.scenes)
    if (s.kind == kamata::view::kindOf(kamata::view::MenuSceneKind::RaceTriangle)) out.push_back(s);
  packets = 0;
  for (const MenuCall& c : r.frame.calls) packets += c.primitive == MenuPrimitive::DirectPacket && c.ints[0] == 0x8003 ? 1 : 0;
  return out;
}

void arrows() {
  // Counter 229: (229 % 120) / 60 = 1, so pass 0 is 0x14 to the right of the passes 1 and 2. The made-up table's x: 1, 3, 15 (passes 0 and 1) and 2, 4 (pass 2), whose third x is the frame's own word 12,
  // about 0x8FE - 0x6C0 = 574; the y about 0x10B2 - 0xF20 = 402 on the RETRY row, the two first vertices on either side of it (the eased halves), the third on it.
  std::size_t packets = 0;
  const std::vector<MenuSceneRequest> retry = arrowsAt(229, 0, packets);
  CHECK(retry.size() == 3 && packets == 3);
  if (retry.size() != 3) return;
  for (const MenuSceneRequest& s : retry) CHECK(s.site == 0x25EF1C);
  const MenuSceneRequest &pass2 = retry[0], &pass1 = retry[1], &pass0 = retry[2];   // made in the game's order: 2, 1, 0
  CHECK(at(pass2, tri::kX0) == 576 && at(pass2, tri::kX1) == 578 && at(pass2, tri::kX2) == 586);
  CHECK(at(pass1, tri::kX0) == 575 && at(pass1, tri::kX1) == 577 && at(pass1, tri::kX2) == 589);
  CHECK(at(pass0, tri::kX0) == 595 && at(pass0, tri::kX1) == 597 && at(pass0, tri::kX2) == 609);
  for (const MenuSceneRequest* s : {&pass2, &pass1, &pass0}) {
    CHECK(at(*s, tri::kY2) == 402 && at(*s, tri::kY0) + at(*s, tri::kY1) == 2 * 402 && at(*s, tri::kY0) <= 402);
  }
  CHECK((pass2.words[tri::kColour] & 0x00FFFFFFu) == 0 && pass2.words[tri::kColour] >> 24 == pass1.words[tri::kColour] >> 24);   // the dark inner arrow: the colour's alpha alone
  CHECK(pass1.words[tri::kColour] == pass0.words[tri::kColour] && (pass0.words[tri::kColour] & 0x00FFFFFFu) == 0xC0A060u);
  // A minute later the passes have swung: pass 0 on the left, the others 0x14 right.
  const std::vector<MenuSceneRequest> later = arrowsAt(289, 0, packets);
  CHECK(later.size() == 3 && at(later[2], tri::kX0) == 575 && at(later[1], tri::kX0) == 595);
  // QUIT GP: the arrows one row (0x14) down.
  const std::vector<MenuSceneRequest> quit = arrowsAt(229, 1, packets);
  CHECK(quit.size() == 3 && at(quit[2], tri::kY2) == 422 && at(quit[2], tri::kX2) == 609);
  // Before counter 0x51 the page draws no arrows.
  CHECK(arrowsAt(0x50, 0, packets).empty() && packets == 0);
}

void quitGrandPrixLeadsToTheMainMenu() {
  Rig r;
  r.state.outside[pause_game::kOutsideMode] = 0;
  r.pause()[pause_game::kState] = pause_game::kStateLeave;
  r.pause()[pause_game::kCounter] = 0x1CC;   // the leave's fade is over (counter past 0x1CB)
  const MenuResult left = r.step("pause_game");
  CHECK(left.kind == MenuResultKind::Exit && left.code == pause_game::kQuit);
  CHECK(r.state.block[word::kState] == 0x11 && r.state.block[word::kLeaveTo] == 1 && r.state.block[blockIndex(0x1E30850)] == 0 && r.state.block[word::kSubMode] == 0);
  CHECK(r.state.block[word::kScreen] == 0x1B && r.state.block[word::kGroup] == 5);   // the Grand Prix runner
  // The runner's state 0x11 with the leave word 1: the menus' loader (done), the music to track 4 (another plays), then the main menu.
  r.services.playing = 2;
  const MenuResult runner = r.step("runner_grand_prix");
  CHECK(runner.kind == MenuResultKind::Stay);
  CHECK(r.state.block[word::kScreen] == 4 && r.state.block[word::kGroup] == 2 && r.state.block[word::kPrelude] == kPreludeNone);
  CHECK(r.services.started.size() == 1 && r.services.started[0] == 4);
}

}  // namespace

int main() {
  arrows();
  quitGrandPrixLeadsToTheMainMenu();
  if (g_failures == 0) std::printf("pause retire: ok\n");
  return g_failures == 0 ? 0 : 1;
}
