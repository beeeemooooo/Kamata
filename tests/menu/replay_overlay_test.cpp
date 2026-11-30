// The replay's overlay (screen RP, `0x25F870`) over made-up race words (K8 RP): the branches walk W16 does not reach (its replay is a Grand Prix with the first view, so mode 0's lap line and rank only). The 99
// trial's lap line, a mode without the rank (Time Attack), the two-player race's lap of the winner flag's player, the camera's view name, the slide's bars and the counter's stop. Walk W16 proves the rest.
#include <cstdint>
#include <cstdio>
#include <optional>

#include "check.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/machine/menu_screen.h"
#include "ui/menu/screens/replay_offer/replay_offer.h"

int g_failures = 0;

namespace {

using namespace kamata::ui::menu;
using kamata::view::MenuCall;
using kamata::view::MenuPrimitive;

class Fake : public MenuServices {
 public:
  std::int32_t sound(Site, SoundFn, std::span<const std::int32_t>) override { return 0; }
  std::uint32_t random(Site) override { return 0; }
};

struct Rig {
  Fake services;
  KitTables tables;
  CallRecorder recorder;
  kamata::career::Record record{};
  kamata::view::MenuCallFrame frame;
  MenuState state;
  MenuPads pads;
  MenuContext context{frame, services, tables, recorder, record};
  std::size_t row = 0;

  Rig(std::uint32_t mode, std::uint32_t counter) {
    row = static_cast<std::size_t>(findScreenByName("replay_offer"));
    state.outside[outside_word::kRaceMode] = mode;
    state.screen[row][replay_offer::kCounter] = counter;
    state.race.lapCount = 3;
  }
  void step() {
    frame.clear();
    recorder.reset();
    MenuKit kit(state, pads, context);
    stepReplayOffer(kit, row);
  }
  std::optional<MenuCall> at(Site site, MenuPrimitive primitive) const {
    for (const MenuCall& c : frame.calls)
      if (c.site == site && c.primitive == primitive) return c;
    return std::nullopt;
  }
  // The pool record behind a text word: the format's address and its first argument (a format record, kind 1), or the cut length (a cut record, kind 3).
  std::uint32_t poolWord(std::uint32_t textWord, std::size_t at) const {
    const std::size_t o = textWord & 0x3FFFFFFFu;
    std::uint32_t v = 0;
    for (int b = 3; b >= 0; --b) v = (v << 8) | static_cast<std::uint8_t>(frame.textPool[o + at + static_cast<std::size_t>(b)]);
    return v;
  }
  std::uint8_t poolByte(std::uint32_t textWord, std::size_t at) const { return static_cast<std::uint8_t>(frame.textPool[(textWord & 0x3FFFFFFFu) + at]); }
  // A format record's first integer argument (byte 1, the format u32, the count u8, the tag u8, then the value).
  std::uint32_t firstArgument(std::uint32_t textWord) const { return poolWord(textWord, 7); }
};

constexpr std::size_t kTextWord = 3;   // the string of `0x250458(font, x, y, string, colour)`

}  // namespace

int main() {
  // The 99 trial (mode 4): "LAP" and the lap in the narrow digits; the rank is drawn.
  {
    Rig r(4, 0x30);
    r.state.race.lapRecordCount = 2;
    r.step();
    const auto lap = r.at(0x25FB5C, MenuPrimitive::Text);
    CHECK(lap && lap->ints[kTextWord] == exeText(0x333E48));
    const auto number = r.at(0x25FBA4, MenuPrimitive::Text);
    CHECK(number && r.poolByte(number->ints[kTextWord], 0) == 1 && r.poolWord(number->ints[kTextWord], 1) == 0x333E50 && r.firstArgument(number->ints[kTextWord]) == 2);
    CHECK(!r.at(0x25FBDC, MenuPrimitive::Text));
    CHECK(r.at(0x25FD1C, MenuPrimitive::Text).has_value());
  }
  // Time Attack (mode 2): "LAP        /" and the laps; no rank. A lap word past the laps shows the laps; 0 shows 1.
  {
    Rig r(2, 0x30);
    r.state.race.lapRecordCount = 7;
    r.step();
    CHECK(r.at(0x25FBDC, MenuPrimitive::Text) && r.at(0x25FBDC, MenuPrimitive::Text)->ints[kTextWord] == exeText(0x32C090));
    const auto number = r.at(0x25FC24, MenuPrimitive::Text);
    CHECK(number && r.firstArgument(number->ints[kTextWord]) == 3);
    CHECK(!r.at(0x25FD1C, MenuPrimitive::Text));
    r.state.race.lapRecordCount = 0;
    r.step();
    CHECK(r.firstArgument(r.at(0x25FC24, MenuPrimitive::Text)->ints[kTextWord]) == 1);
  }
  // Two players (mode 6): the lap of the player the winner flag names; no rank.
  {
    Rig r(6, 0x30);
    r.state.race.lapRecordCount = 1;
    r.state.race.altRecordCount = 1;
    r.state.race.secondRecordCount = 2;
    r.state.race.player = 1;
    r.step();
    CHECK(r.firstArgument(r.at(0x25FC24, MenuPrimitive::Text)->ints[kTextWord]) == 2);
    CHECK(!r.at(0x25FD1C, MenuPrimitive::Text));
    r.state.race.player = 0;
    r.step();
    CHECK(r.firstArgument(r.at(0x25FC24, MenuPrimitive::Text)->ints[kTextWord]) == 1);
  }
  // The camera's view: view 3's name (the table's fourth entry) through "%s"; the rank of a Grand Prix is the place plus one.
  {
    Rig r(0, 0x30);
    r.state.race.replayView = 3;
    r.state.race.playerRank = 4;
    r.step();
    const auto name = r.at(0x25FEBC, MenuPrimitive::Text);
    CHECK(name && r.poolWord(name->ints[kTextWord], 1) == 0x333DB0 && r.firstArgument(name->ints[kTextWord]) == stackCopyOfExeText(0x32C0B8 + 3 * 0x10));
    CHECK(r.firstArgument(r.at(0x25FD70, MenuPrimitive::Text)->ints[kTextWord]) == 5);
  }
  // The slide: at counter 5 the bars are 10 rows high and no text is drawn; the counter steps and stops at 0x50.
  {
    Rig r(0, 5);
    r.step();
    const auto top = r.at(0x25FF1C, MenuPrimitive::Fill);
    CHECK(top && top->extra[3] == 10);
    for (const MenuCall& c : r.frame.calls) CHECK(c.primitive != MenuPrimitive::Text);
    CHECK(r.state.screen[r.row][replay_offer::kCounter] == 6);
    r.state.screen[r.row][replay_offer::kCounter] = 0x50;
    r.step();
    CHECK(r.state.screen[r.row][replay_offer::kCounter] == 0x50);
    replay_offer::resetCounter(r.state, r.row);
    CHECK(r.state.screen[r.row][replay_offer::kCounter] == 0);
  }
  if (g_failures == 0) std::printf("menu_replay_overlay_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
