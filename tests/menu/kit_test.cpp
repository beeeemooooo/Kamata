// The menus' kit over made-up data (no trace, no executable): what it promises the screens. The list cursor (wrap, stop at the ends, the repeat word's bits), the colour table's fade and its save slots, the gauge, entering
// a screen (what it clears), the fades' counters, each call's site and index in the frame, and the state's hash.
#include <cstdio>
#include <memory>

#include "check.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/machine/menu_machine.h"

int g_failures = 0;

namespace {

using namespace kamata::ui::menu;
using kamata::view::MenuPrimitive;

class Fake : public MenuServices {
 public:
  std::int32_t sound(Site site, SoundFn fn, std::span<const std::int32_t> args) override {
    last = {site, fn, args.empty() ? 0 : args[0]};
    ++count;
    return 0;
  }
  std::uint32_t random(Site) override { return 0; }
  struct Last {
    Site site = 0;
    SoundFn fn = SoundFn::Cue;
    std::int32_t first = 0;
  } last;
  int count = 0;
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
  Rig() {
    tables.gaugeDivisor = 1000.0f;   // made up, like the table
    for (std::size_t i = 0; i < tables.gauge.size(); ++i) tables.gauge[i] = static_cast<std::int32_t>(i) * 10;   // made up: a straight line
  }
  MenuKit kit() { return MenuKit(state, pads, context); }
};

}  // namespace

int main() {
  // The list cursor: down wraps, up wraps, the stop-at-ends flag stops, the cue plays only on a move, fewer than two items clear.
  {
    Rig r;
    MenuKit k = r.kit();
    r.pads.pad[0].repeat = kPadDown;
    CHECK(k.listNav(0x100, 3, 0, 0, 7));
    CHECK(r.state.block[word::kSelV] == 1 && r.state.block[word::kSelVPrev] == 0);
    CHECK(r.services.count == 1 && r.services.last.first == 7 && r.services.last.site == 0x24D650);
    k.listNav(0x100, 3, 0, 0, -1);
    k.listNav(0x100, 3, 0, 0, -1);
    CHECK(r.state.block[word::kSelV] == 0);                       // wrapped
    CHECK(r.services.count == 1);                                  // -1: no cue
    r.pads.pad[0].repeat = kPadUp;
    CHECK(k.listNav(0x100, 3, 0, 0, -1) && r.state.block[word::kSelV] == 2);   // wrapped up
    r.state.block[word::kSelV] = 0;
    CHECK(!k.listNav(0x100, 3, 2, 0, -1) && r.state.block[word::kSelV] == 0);  // stops at the end
    r.pads.pad[0].repeat = 0;
    CHECK(!k.listNav(0x100, 3, 0, 0, -1));
    r.state.block[word::kSelV] = 2;
    CHECK(!k.listNav(0x100, 1, 0, 0, -1) && r.state.block[word::kSelV] == 0);  // fewer than two items: cleared
    r.pads.pad[0].repeat = kPadRight;
    CHECK(k.listNav(0x100, 4, 1, 0, -1) && r.state.block[word::kSelH] == 1);   // the horizontal axis
  }

  // The colour table: the fade lowers the alpha with clamps, the slots save and restore, and the call carries site and index.
  {
    Rig r;
    MenuKit k = r.kit();
    r.state.kit.colours[5] = 0x80102030u;
    k.colourSave(0x200, 0, 5);
    k.colourFade(0x204, 5, 0x30);
    CHECK(k.colour(0x208, 5) == 0x50102030u);
    k.colourFade(0x204, 5, 0x100);
    CHECK((r.state.kit.colours[5] >> 24) == 0);
    k.colourFade(0x204, 5, -0x200);
    CHECK((r.state.kit.colours[5] >> 24) == 0xFF);
    k.colourRestore(0x20C, 0, 5);
    CHECK(r.state.kit.colours[5] == 0x80102030u);
    CHECK(r.frame.calls.size() == 6);
    CHECK(r.frame.calls[1].primitive == MenuPrimitive::ColourFade && r.frame.calls[1].site == 0x204 && r.frame.calls[1].index == 0);
    CHECK(r.frame.calls[3].primitive == MenuPrimitive::ColourFade && r.frame.calls[3].index == 1);   // the second call from the same site
  }

  // Playtest 3.1, the gearbox letters' pattern over a word past the table (0x130 = 0xF0 + 0x40): the first tick reads 0 there; its restore leaves entry 0xF0's word, which the next tick's fade lowers and
  // carries in the call (the builder's table cannot hold it), a zero step too. Words beyond the past-table ones stay unread.
  {
    Rig r;
    MenuKit k = r.kit();
    r.state.kit.colours[0xF0] = 0x8000B2FFu;
    const auto tick = [&](int step) {
      k.colourSave(0x300, 0, 0xF0);
      k.colourFade(0x304, 0x130, step);
      const std::uint32_t drawn = k.colour(0x308, 0x130);
      k.colourRestore(0x30C, 0, 0x130);
      return drawn;
    };
    CHECK(tick(0x50) == 0);
    CHECK(r.state.kit.pastTable[0x30] == 0x8000B2FFu);
    r.frame.calls.clear();
    CHECK(tick(0x50) == 0x3000B2FFu);
    namespace colour = kamata::view::menu_colour;
    CHECK(r.frame.calls[1].primitive == MenuPrimitive::ColourFade && colour::carriesWord(r.frame.calls[1]) && colour::carriedWord(r.frame.calls[1]) == 0x3000B2FFu);
    r.frame.calls.clear();
    CHECK(tick(0) == 0x8000B2FFu && colour::carriesWord(r.frame.calls[1]) && colour::carriedWord(r.frame.calls[1]) == 0x8000B2FFu);
    r.frame.calls.clear();
    k.colourFade(0x310, 5, 0x10);   // a word of the table carries nothing
    CHECK(!colour::carriesWord(r.frame.calls[0]));
    k.colourRestore(0x314, 0, 0x140);   // past the kept words: nothing written, zero read
    CHECK(k.colour(0x318, 0x140) == 0);
  }

  // The gauge on the made-up line: halfway between two steps interpolates, the end returns the scale, a negative value is zero.
  {
    Rig r;
    MenuKit k = r.kit();
    CHECK(k.gauge(1, -1, 10, 100) == 0.0f);
    CHECK(k.gauge(1, 10, 10, 100) == 100.0f * static_cast<float>(r.tables.gauge[19]) / 200.0f);
    CHECK(k.gauge(1, 5, 19, 100) == 100.0f * static_cast<float>(r.tables.gauge[5]) / 200.0f);   // a whole step
    CHECK(k.gaugeEased(1, -1, 20, 70, 120, 127) == 0.0f && k.gaugeEased(1, 120, 20, 70, 120, 127) == 0.0f);
    CHECK(k.gaugeEased(1, 50, 20, 70, 120, 127) == 127.0f);   // between a and b: the full scale
  }

  // Entering a screen writes the screen and the group, and with reset clears the state's words; the selection of the other screen is cleared too.
  {
    Rig r;
    MenuKit k = r.kit();
    r.state.block[word::kState] = 3;
    r.state.block[word::kSelV] = 2;
    r.state.block[word::kPrelude] = 9;
    k.enterScreen(0x300, 0x11, 3, 1);
    CHECK(r.state.block[word::kScreen] == 0x11 && r.state.block[word::kGroup] == 3);
    CHECK(r.state.block[word::kState] == 0 && r.state.block[word::kSelV] == 0 && r.state.block[word::kPrelude] == 9);
    k.enterScreen(0x300, 5, -1, 0);
    CHECK(r.state.block[word::kScreen] == 5 && r.state.block[word::kGroup] == 3);
  }

  // The fades: the entering fade says 2 on its first step and 1 on its last (and starts over), the leaving fade says true on its 32nd step.
  {
    Rig r;
    MenuKit k = r.kit();
    CHECK(k.fadeInStep(1) == 2);
    int steps = 1, last = 2;
    while (last != 1) {
      last = k.fadeInStep(1);
      ++steps;
    }
    CHECK(steps == 32 && r.state.kit.fadeIn == 0x80);
    int out = 1;
    while (!k.fadeOutStep(2)) ++out;
    CHECK(out == 32 && r.state.kit.fadeOut == 0);
  }

  // The state: equal states hash alike, one word apart they do not, a screen's pool is its own (padding free struct, read and written by copy).
  {
    struct Local {
      std::uint32_t a;
      std::uint32_t b;
    };
    static_assert(fitsPool<Local>);
    MenuState a = makeMenuStart(), b = makeMenuStart();
    CHECK(hashMenuState(a) == hashMenuState(b));
    writePool(a, 1, Local{7, 9});
    CHECK(hashMenuState(a) != hashMenuState(b));
    CHECK(readPool<Local>(a, 1).b == 9 && readPool<Local>(a, 0).a == 0);
    b.kit.colours[200] = 1;
    CHECK(hashMenuState(b) != hashMenuState(makeMenuStart()));
  }

  // The button-hint strip over made-up sprite ids: nothing is drawn until the fade of the old set reaches its middle (8 steps), then the wanted set's glyphs, lines and labels with the fade's tint, and the fade
  // ends after 17 steps; set 0 draws nothing; row 1 (the handler word not 0x50001) adds the two closing packets; the controller type picks the glyph sprites.
  {
    Rig r;
    for (std::size_t row = 0; row < 2; ++row)
      for (std::size_t i = 0; i < 9; ++i) r.tables.hintSprites[row][i] = static_cast<std::uint32_t>(0x100 * (row + 1) + i);   // made up
    r.state.outside[outside_word::kFlowHandler] = 0x50001;
    MenuKit k = r.kit();
    r.state.kit.strip.wanted = 2;   // what `hintSet(kit, site, 2)` leaves
    for (int step = 0; step < 8; ++step) {
      k.hintStrip();
      CHECK(r.frame.calls.empty());   // the old set (none) fades out first
      CHECK(r.state.kit.strip.shown == 0);
    }
    CHECK(r.state.kit.strip.tint == 0x10181818u && r.state.kit.strip.animFlags == 3);
    k.hintStrip();   // the middle: position 0, the new set appears fully transparent
    CHECK(r.state.kit.strip.shown == 2 && r.state.kit.strip.tint == 0x181818u);
    int sprites = 0, texts = 0, lines = 0;
    for (const auto& c : r.frame.calls) {
      sprites += c.primitive == MenuPrimitive::Sprite;
      texts += c.primitive == MenuPrimitive::Text;
      lines += c.primitive == MenuPrimitive::GradientLine;
    }
    CHECK(sprites == 5 && texts == 3 && lines == 4);
    CHECK(r.frame.calls[0].primitive == MenuPrimitive::Sprite && r.frame.calls[0].ints[0] == 0x102 && r.frame.calls[0].ints[1] == 0x2E && r.frame.calls[0].site == 0x2C055C);   // the glyph of the table's word 2, x = 86 - 40
    CHECK(r.frame.calls[0].ints[5] == 0x181818u);
    CHECK(r.frame.calls[3].primitive == MenuPrimitive::Text && r.frame.calls[3].site == 0x2C0B44 && r.frame.calls[3].ints[0] == 3);
    for (int step = 0; step < 8; ++step) k.hintStrip();
    CHECK(r.state.kit.strip.animFlags == 5 && r.state.kit.strip.tint == 0x80181818u);   // finished: fully opaque
    r.pads.pad[0].controllerType = 3;
    r.state.kit.strip.wantedPort = 0;
    k.hintStrip();
    CHECK(r.state.kit.strip.controllerFlag == 1);
    // The hash follows the strip's state.
    MenuState a = makeMenuStart(), b = makeMenuStart();
    b.kit.strip.animPosition = 3;
    CHECK(hashMenuState(a) != hashMenuState(b));
    // Set 0 draws nothing, and row 1 closes with two packets.
    Rig q;
    q.state.outside[outside_word::kFlowHandler] = 0x20000;
    MenuKit kq = q.kit();
    kq.hintStrip();
    CHECK(q.state.kit.strip.row == 1 && q.state.kit.strip.font == 0xF && q.frame.calls.size() == 2 && q.frame.calls[0].primitive == MenuPrimitive::DirectPacket);
  }

  // The loader's poll: a services object that does not answer says done; the answer reaches the kit call.
  {
    Rig r;
    MenuKit k = r.kit();
    CHECK(k.loader(0x100, LoaderFn::FileLoad, {1, 2, 3}) == 1);
  }

  // The information line over a made-up bank (text 1: "AB", a new line, "C", the end of the page): the first tick draws one glyph, the typing counter then lets a glyph more appear every 16 counts; a new text
  // restarts; a text id the bank does not hold becomes 0 in the screen's word; without a bank nothing is drawn.
  {
    class Bank : public TextBank {
     public:
      std::uint32_t count() const override { return 3; }
      std::uint16_t half(std::uint32_t id, std::uint32_t index) const override {
        static const std::uint16_t kText1[] = {0x41 + 0x40, 0x42 + 0x40, 1, 0x43 + 0x40, 0x25};
        return id == 1 && index < 5 ? kText1[index] : 0;
      }
    } bank;
    const auto heapR = std::make_unique<Rig>();   // on the heap: a Rig is large and the sanitiser's frames are larger
    Rig& r = *heapR;
    r.tables.textBank = &bank;
    r.state.kit.info = {};
    MenuKit k = r.kit();
    k.infoLine(0x200, 1);
    CHECK(r.frame.calls.size() == 2 && r.frame.calls[0].primitive == MenuPrimitive::InfoLine && r.frame.calls[1].primitive == MenuPrimitive::InfoGlyph && r.frame.calls[1].ints[0] == 0x41);
    CHECK(r.state.kit.info.typed == 0xB && r.state.kit.info.state == 1 && r.state.kit.info.pageEnd == 1);
    for (int i = 0; i < 40; ++i) k.infoLine(0x200, 1);
    const auto last = r.frame.calls.back();
    CHECK(last.primitive == MenuPrimitive::InfoGlyph && last.ints[0] == 0x43 && last.ints[2] == 0x176 + 0x12 && last.ints[1] == 0x1E);   // the new line moved the pen down and back to the margin
    r.state.block[word::kTextId] = 9;
    k.infoLine(0x200, 9);
    CHECK(r.state.block[word::kTextId] == 0 && k.infoNextPage() == false);
    // Pages: text 2 is "A" end, an empty page, "B" end; wanting page 2 types "B".
    class Pages : public TextBank {
     public:
      std::uint32_t count() const override { return 3; }
      std::uint16_t half(std::uint32_t id, std::uint32_t index) const override {
        static const std::uint16_t kText[] = {0x41 + 0x40, 0x25, 0x25, 0x42 + 0x40, 0x25, 0};
        return id == 2 && index < 6 ? kText[index] : 0;
      }
    } pages;
    const auto heapP = std::make_unique<Rig>();
    Rig& p = *heapP;
    p.tables.textBank = &pages;
    p.state.kit.info.lineOffset = p.state.kit.info.mirror = 2;
    p.state.kit.info.lastId = 2;
    MenuKit kp = p.kit();
    kp.infoLine(0x200, 2);
    CHECK(p.frame.calls.size() == 2 && p.frame.calls[1].ints[0] == 0x42);
    // Without a bank the restart still clears the word a screen sets to show a new entry.
    const auto heapN = std::make_unique<Rig>();
    Rig& none = *heapN;
    none.state.block[blockIndex(0x1E30844)] = 1;
    MenuKit kn = none.kit();
    kn.infoLine(0x200, 1);
    CHECK(none.frame.calls.size() == 1 && none.frame.calls[0].primitive == MenuPrimitive::InfoLine && none.state.block[blockIndex(0x1E30844)] == 0);
  }

  {   // The race-side animation entry (race::Animation, 0x2B6AC0): a run to its end, a reversing run (the next start is mirrored, the position goes on from where the step left it) and the lap list's timed row.
    using namespace kamata::ui::menu::kit::ext::race;
    const auto heap = std::make_unique<Rig>();
    Rig& rig = *heap;
    MenuKit kit = rig.kit();
    Animation a;
    CHECK(animationStart(kit, 0x100, 5, a, 0, 0, 3, 1) == 0 && a.flags == 1);
    CHECK(animationStart(kit, 0x100, 5, a, 0, 0, 3, 1) == -1);   // already set up
    CHECK(animationRestart(kit, 0x100, 5, a) == 0 && a.flags == 3 && a.position == 0);
    for (int i = 0; i < 3; ++i) animationStep(kit, 0x100, a);
    CHECK(a.position == 3 && a.flags == 3);
    animationStep(kit, 0x100, a);   // 4 > 3: the run ends
    CHECK(a.flags == 5 && animationStatus(kit, 0x100, 5, a) == 2);
    Animation r;
    r.flags = 1 | 2 | 8;
    r.position = 3;
    r.start = 1;
    r.step = 1;
    r.low = 0;
    r.high = 3;
    animationStep(kit, 0x100, r);   // 4 > 3 with the reverse bit: the step turns, the start is mirrored ((3 - 1) + 0), the position stays
    CHECK(r.step == -1 && r.start == 2 && r.position == 4 && r.flags == 1);
    CHECK(animationRelease(kit, 0x100, r) == 0 && r.flags == 0 && animationRelease(kit, 0x100, r) == -1);
    // K8 U4b: `0x2B66E8` frees any entry (-1 when it is not set up) and makes its helper call with the entry's index; `animationAdvance` is the step without a call (the screen position page's arrows: 10 down to 0,
    // 11 positions, then finished).
    Animation f;
    CHECK(animationStart(kit, 0x100, 4, f, 10, 0, 10, -1) == 0 && animationRestart(kit, 0x100, 4, f) == 0);
    const std::size_t callsBefore = rig.frame.calls.size();
    for (int i = 0; i < 10; ++i) animationAdvance(f);
    CHECK(rig.frame.calls.size() == callsBefore && f.position == 0 && f.flags == 3);
    animationAdvance(f);
    CHECK(f.flags == 5 && animationStatus(kit, 0x100, 4, f) == 2);
    CHECK(animationFree(kit, 0x104, 4, f) == 0 && f.flags == 0 && animationFree(kit, 0x104, 4, f) == -1);
    CHECK(rig.frame.calls.back().site == 0x104 && rig.frame.calls.back().ints[0] == 0x2B66E8 && rig.frame.calls.back().ints[1] == 4);
    // Three laps with one timed: the list draws one row each (a text per row) and ends with the animation's step.
    const auto heapL = std::make_unique<Rig>();
    Rig& lap = *heapL;
    lap.state.race.lapCount = 3;
    lap.state.race.lapRecordCount = 2;
    lap.state.race.lapTimes[0] = 61234;
    MenuKit kl = lap.kit();
    Animation none;
    lapList(kl, none);
    int texts = 0;
    for (const auto& call : lap.frame.calls) texts += call.primitive == MenuPrimitive::Text ? 1 : 0;
    CHECK(texts == 4);   // three rows and the current lap's marker
  }

  {
    // K8 U6: the course card's easing (`0x27E0B8`, `view::courseCardEase`): 1 a tick toward four times the row's byte, from either side, and still once there; the draw takes the quarters divided by 4.
    using kamata::view::courseCardEase, kamata::view::courseCardQuarters, kamata::view::courseCardRow;
    CHECK(courseCardEase(0, 3) == 1 && courseCardEase(11, 3) == 12 && courseCardEase(12, 3) == 12 && courseCardEase(13, 3) == 12 && courseCardEase(40, 0) == 39);
    std::int32_t held = 0;
    for (int tick = 0; tick < 100; ++tick) held = courseCardEase(held, 20);
    CHECK(held == 80 && courseCardQuarters(held) == 20 && courseCardQuarters(7) == 1);
    CHECK(courseCardRow(119, 60) == 1 && courseCardRow(120, 60) == 2 && courseCardRow(5, 0) == 0);
    // The held values are kit-wide (`KitState`) and in the state's hash.
    const auto heapE = std::make_unique<Rig>();
    MenuState before = heapE->state;
    heapE->state.kit.courseCardFade = 4;
    CHECK(hashMenuState(before) != hashMenuState(heapE->state));
  }

  if (g_failures == 0) std::printf("menu kit: ok\n");
  return g_failures == 0 ? 0 : 1;
}
