// V0 for the race HUD's layout, first stage (src/render/hud/hud_layout.h, docs/behaviour/hud.md 7): the generated `0x2538F0` (which calls the generated `0x2524E0`) against `layoutHud`
// over a real image whose HUD records are fuzzed. The generated functions run on the machine of the oracle's entry snapshot with a recorder in place of every callee that draws; the
// list of recorded calls, in order, is compared with the list `layoutHud` makes from the same record. `0x258048` (the colour table) answers a tagged word, so that every colour
// the original passes names its table index (or is an immediate).
//
//   v0_hud_layout <tree.kotr> [--iterations N] [--seed S]
//
// Skipped (77) without the snapshot. Fuzzed: every kind of the game (0 to 26: the plain digits' kinds, kind 0x13's revs digits, kind 0x14's gear reel; the sweep gauges' own draw is in `0x251E78`, a recorder here), race modes 0 to 5 (the duel, K6 M4: its opponent word and computer cars name the markers), the digits' sources (place, car count, speed,
// gear, the times, the lap rows, the lap and the lap count) and the car's light. The record's row positions are the loader's and stay as the snapshot has them.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <variant>
#include <vector>

#include "oracle_import/oracle_tree.h"
#include "assets/hud/hud_files.h"
#include "render/hud/hud_layout.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"
#include "tree_machine.h"
#include "v0.h"

extern "C++" {
void sub_002538F0_0x2538f0(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00217E78_0x217e78(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);

// The generated functions name their callees in a branch they take only when the registry lacks one; every one is registered below, so these only satisfy the linker.
#define KAMATA_LAYOUT_LINK_STUB(name)   void name(std::uint8_t*, R5900Context*, PS2Runtime*) { std::abort(); }
KAMATA_LAYOUT_LINK_STUB(sub_00215C48_0x215c48)

KAMATA_LAYOUT_LINK_STUB(sub_0021F980_0x21f980)
KAMATA_LAYOUT_LINK_STUB(sub_0021FCE8_0x21fce8)
KAMATA_LAYOUT_LINK_STUB(sub_00250458_0x250458)
KAMATA_LAYOUT_LINK_STUB(sub_00251E78_0x251e78)
KAMATA_LAYOUT_LINK_STUB(sub_00252CC0_0x252cc0)
KAMATA_LAYOUT_LINK_STUB(sub_00252E50_0x252e50)
KAMATA_LAYOUT_LINK_STUB(sub_00253080_0x253080)
KAMATA_LAYOUT_LINK_STUB(sub_00253228_0x253228)
KAMATA_LAYOUT_LINK_STUB(sub_00253410_0x253410)
KAMATA_LAYOUT_LINK_STUB(sub_00253568_0x253568)
KAMATA_LAYOUT_LINK_STUB(sub_00258048_0x258048)
KAMATA_LAYOUT_LINK_STUB(sub_00258080_0x258080)
KAMATA_LAYOUT_LINK_STUB(sub_002581B8_0x2581b8)
KAMATA_LAYOUT_LINK_STUB(sub_00258298_0x258298)
#undef KAMATA_LAYOUT_LINK_STUB
}

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;
using kamata::v0::Rng;
using kamata::render::hud::ColourRef;
using kamata::render::hud::HudDraw;
namespace draw = kamata::render::hud::draw;

constexpr int kExitSkip = 77;

// The words the original reads: the records (A: the numbers, B: the kind, the car count and the lap rows, with the packet pointers), the hub, the car and the sprite table.
constexpr std::uint32_t kRecordA = 0x335020, kRecordB = 0x335028, kHub = 0x1DBFCE0, kNodeBits = 0x1DB36FC, kSpriteTable = 0x307450;
constexpr std::uint32_t kRaceMode = kHub, kLapThreshold = kHub + 0x2C, kPlayerList = kHub + 0x38;
constexpr std::uint32_t kPacketBackdrop = 0x1E30798, kPacketRace = 0x1E30AE8, kPacketRaceTwo = 0x1E30AF4;
constexpr std::uint32_t kPanelAPointer = 0x14, kPanelBPointer = 0x18;   // in record B
constexpr std::uint32_t kSentinelA = 0xA0000000u, kSentinelB = 0xB0000000u, kSentinelBackdrop = 0xC0000000u, kSentinelRace = 0xD0000000u, kSentinelRaceTwo = 0xF0000000u;
constexpr std::uint32_t kLapCars = 0x1DC0A28, kTimeLimit = 0x1DC0A14, kCarWords = 0x1DBFDA0, kRevBands = 0x32B6B8;   // the lap's car table, the time limit, the two players' class and variant words (0x70 apart), the tachometer's red zones
constexpr std::uint32_t kTableTag = 0xC0100000u;
constexpr std::uint32_t kRivalSentinel = 0xE0000000u, kComputerList = kHub + 0x40, kOpponent = kHub + 0xC;   // the computer list's cars (a fuzzed duel's rivals) and the duel's opponent word
constexpr std::uint32_t kPacketCursor = 0x3470A0, kPacketScratch = 0x01FE0000;

kamata::v1::TreeMachine* g_machine = nullptr;
std::vector<HudDraw> g_log;
unsigned g_unexpected = 0;

std::int32_t argument(R5900Context* ctx, unsigned n) { return static_cast<std::int32_t>(GPR_U32(ctx, 4 + n)); }
std::uint32_t uargument(R5900Context* ctx, unsigned n) { return GPR_U32(ctx, 4 + n); }
void giveBack(R5900Context* ctx) { ctx->pc = GPR_U32(ctx, 31); }

ColourRef colourOf(std::uint32_t word) { return (word & 0xFFF00000u) == kTableTag ? ColourRef{true, word & 0xFFFFFu} : ColourRef{false, word}; }

std::uint32_t get32(std::span<const std::uint8_t> ram, std::uint32_t address) {
  std::uint32_t value = 0;
  std::memcpy(&value, ram.data() + address, 4);
  return value;
}
void put32(std::span<std::uint8_t> ram, std::uint32_t address, std::uint32_t value) { std::memcpy(ram.data() + address, &value, 4); }

constexpr std::int32_t kLapArrowSprite = 0x102;   // the lap sign's arrow: `0x254870` writes its width into the sprite table before each call (`0x254FC0`)

void recordSprite(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime*) {
  // The callee declares its position and cell as shorts: they are truncated as the callee reads them.
  draw::Sprite call{argument(ctx, 0), static_cast<std::int16_t>(argument(ctx, 1)), static_cast<std::int16_t>(argument(ctx, 2)), static_cast<std::int16_t>(argument(ctx, 3)),
                    static_cast<std::int16_t>(argument(ctx, 4)), colourOf(uargument(ctx, 5))};
  if (call.index == kLapArrowSprite) {   // the width the caller wrote is part of the call (Kamata's `draw::Sprite::width`); a zero-wide arrow draws nothing, and Kamata leaves it out
    std::int16_t width = 0;
    std::memcpy(&width, rdram + kSpriteTable + 24 * static_cast<std::uint32_t>(kLapArrowSprite) + 16, 2);
    call.width = width;
  }
  if (call.width != 0) g_log.push_back(call);
  giveBack(ctx);
}
void recordPointer(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log.push_back(draw::Pointer{argument(ctx, 0)});
  giveBack(ctx);
}
// 0x21F980(cursor, base, packet): hands the cursor back; the packet says which file's packet it is.
void recordUpload(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  using Source = draw::Upload::Source;
  Source source = Source::PanelA;
  switch (uargument(ctx, 2)) {
    case kSentinelA: source = Source::PanelA; break;
    case kSentinelB: source = Source::PanelB; break;
    case kSentinelBackdrop: source = Source::Backdrop; break;
    case kSentinelRace: source = Source::Race; break;
    case kSentinelRaceTwo: source = Source::RaceTwo; break;
    default: ++g_unexpected; return giveBack(ctx);
  }
  g_log.push_back(draw::Upload{source});
  SET_GPR_U32(ctx, 2, GPR_U32(ctx, 4));
  giveBack(ctx);
}
void recordFrame(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log.push_back(draw::Frame{argument(ctx, 0), argument(ctx, 1)});
  giveBack(ctx);
}
void recordRows(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log.push_back(draw::Rows{argument(ctx, 0), argument(ctx, 1)});
  giveBack(ctx);
}
void recordLine(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log.push_back(draw::Line{argument(ctx, 0), argument(ctx, 1)});
  giveBack(ctx);
}
void recordBox(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log.push_back(draw::Box{argument(ctx, 0)});
  giveBack(ctx);
}
std::int32_t g_mode = 0;   // the race mode of the run: it says what a computer car's marker is
void recordMap(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  // The original's third argument is a car's record address (hud.md 9.4); the layout names which marker the call stands for. The computer list holds sentinels `kRivalSentinel + 0x10 k`: in the duel
  // (mode 1) computer k is the rival marker k, in the other modes the call that names one is the leader's (0x215C48 answers 0 here: computer 0); any other address is the player's car.
  const std::uint32_t car = uargument(ctx, 2);
  std::int32_t marker = kamata::view::kPlayerMarker;
  if (car >= kRivalSentinel && car < kRivalSentinel + 0x10u * kamata::view::kMaxRivals) marker = g_mode == 1 ? kamata::view::kRivalMarker + static_cast<std::int32_t>((car - kRivalSentinel) / 0x10u) : kamata::view::kLeaderMarker;
  g_log.push_back(draw::Map{argument(ctx, 0), colourOf(uargument(ctx, 1)), marker});
  giveBack(ctx);
}
// 0x258048(index): the colour of the table, as a tagged word that names its index.
void answerColour(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  SET_GPR_U32(ctx, 2, kTableTag | (GPR_U32(ctx, 4) & 0xFFFFFu));
  giveBack(ctx);
}
void nothing(std::uint8_t*, R5900Context* ctx, PS2Runtime*) { giveBack(ctx); }
// The graphics state the original sets between its draws (docs/behaviour/hud-state.md): the calls and their arguments, in order. `layoutHud` draws every kind it lays out in one state
// (standard alpha blending, bilinear, no alpha test), so these must be the same calls in every run: a call that differs would be a state change the layout does not carry.
struct StateCall {
  std::uint32_t function = 0;
  std::array<std::uint32_t, 8> arguments{};
  bool operator==(const StateCall&) const = default;
};
std::vector<StateCall> g_state;
void recordState(std::uint32_t function, R5900Context* ctx, unsigned argumentCount) {
  StateCall call;
  call.function = function;
  for (unsigned n = 0; n < argumentCount; ++n) call.arguments[n] = uargument(ctx, n);   // the callee's declared arguments: the other registers are whatever the caller left
  g_state.push_back(call);
  giveBack(ctx);
}
void recordTest(std::uint8_t*, R5900Context* ctx, PS2Runtime*) { recordState(0x258080u, ctx, 8); }
void recordBlend(std::uint8_t*, R5900Context* ctx, PS2Runtime*) { recordState(0x2581B8u, ctx, 5); }
void recordStateReset(std::uint8_t*, R5900Context* ctx, PS2Runtime*) { recordState(0x258298u, ctx, 1); }
void answerZero(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  SET_GPR_U32(ctx, 2, 0);
  giveBack(ctx);
}
// 0x250458(font, x, y, string, colour): the two-player race's "/" (the string is read from the machine's memory).
void recordText(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime*) {
  std::string text(reinterpret_cast<const char*>(rdram + (uargument(ctx, 3) & 0x01FFFFFFu)));
  g_log.push_back(draw::Text{argument(ctx, 0), argument(ctx, 1), argument(ctx, 2), std::move(text), colourOf(uargument(ctx, 4))});
  giveBack(ctx);
}
// Calls the layout never makes: reaching one is a difference.
void unexpected(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  ++g_unexpected;
  giveBack(ctx);
}

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

std::string describe(const HudDraw& d) {
  char text[160];
  if (const auto* s = std::get_if<draw::Sprite>(&d)) {
    std::snprintf(text, sizeof text, "sprite %d at (%d, %d) cell (%d, %d) colour %s%x", s->index, s->x, s->y, s->column, s->row, s->colour.fromTable ? "table " : "", s->colour.value);
  } else {
    std::snprintf(text, sizeof text, "call %zu", d.index());
  }
  return text;
}

}  // namespace

int main(int argc, char** argv) {
  const char* path = nullptr;
  unsigned iterations = 20000;
  std::uint64_t seed = 0x4C41594Full;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--iterations") == 0 && i + 1 < argc) iterations = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10);
    else path = argv[i];
  }
  std::vector<std::uint8_t> file;
  if (path == nullptr || !readFile(path, file)) {
    std::printf("SKIP: no snapshot file%s%s\n", path ? " at " : "", path ? path : "");
    return kExitSkip;
  }
  auto opened = TreeReader::open(file);
  if (!opened.ok()) {
    std::printf("ERROR: %s: %s\n", path, opened.error.c_str());
    return 2;
  }
  TreeReader reader = std::move(opened.value);
  kamata::v1::TreeMachine machine;
  g_machine = &machine;
  TreeRecord record;
  bool loaded = false;
  while (reader.next(record)) {
    if (record.kind != TreeRecordKind::Entry) continue;
    const char* why = nullptr;
    if (!machine.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
      std::printf("ERROR: %s\n", why);
      return 2;
    }
    loaded = true;
    break;
  }
  if (!loaded) {
    std::printf("ERROR: no entry record in %s\n", path);
    return 2;
  }
  const std::vector<std::uint8_t> baseRam(machine.ram().begin(), machine.ram().end());
  const std::vector<std::uint8_t> baseScratch(machine.scratchpad().begin(), machine.scratchpad().end());

  // The widths of the speed digits in the executable's sprite table, which the layout is given.
  const auto speedDigitWidth = [&](std::int32_t kind) {
    std::uint16_t width = 0;
    std::memcpy(&width, baseRam.data() + kSpriteTable + 24 * static_cast<std::uint32_t>(kamata::render::hud::speedDigitSprite(kind)) + 16, 2);
    return static_cast<std::int32_t>(static_cast<std::int16_t>(width));
  };

  machine.registerFunction(0x2538F0u, &sub_002538F0_0x2538f0);
  machine.registerFunction(0x252CC0u, &recordSprite);
  machine.registerFunction(0x251E78u, &recordPointer);
  machine.registerFunction(0x21F980u, &recordUpload);
  machine.registerFunction(0x253228u, &recordFrame);
  machine.registerFunction(0x252E50u, &recordRows);
  machine.registerFunction(0x253080u, &recordLine);
  machine.registerFunction(0x253410u, &recordBox);
  machine.registerFunction(0x253568u, &recordMap);
  machine.registerFunction(0x258048u, &answerColour);
  machine.registerFunction(0x258298u, &recordStateReset);
  machine.registerFunction(0x258080u, &recordTest);
  machine.registerFunction(0x2581B8u, &recordBlend);
  machine.registerFunction(0x21FCE8u, &nothing);
  machine.registerFunction(0x215C48u, &answerZero);
  machine.registerFunction(0x250458u, &recordText);
  machine.registerFunction(0x217E78u, &sub_00217E78_0x217e78);

  // All 27 kinds of the game (the pointer's own call, `0x251E78`, is a recorder here: the sweep gauges' state calls and sprite are checked by `hud_sweep` units and the GS stream, formats/HUD.md 7; this run checks what `0x2524E0`
  // draws for each kind, kind 0x13's revs digits and kind 0x14's gear reel included).
  static const std::uint32_t kinds[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26};
  static const std::uint32_t modes[] = {0, 0, 1, 1, 2, 3, 4, 4, 5, 6, 6, 6};
  Rng rng(seed);
  unsigned compared = 0, differing = 0, refused = 0, printed = 0, stateDiffering = 0;
  for (unsigned n = 0; n < iterations; ++n) {
    std::memcpy(machine.mutableRam().data(), baseRam.data(), baseRam.size());
    std::memcpy(machine.mutableScratchpad().data(), baseScratch.data(), baseScratch.size());
    auto ram = machine.mutableRam();
    const std::uint32_t a = get32(ram, kRecordA), b = get32(ram, kRecordB), car = get32(ram, kPlayerList);

    kamata::view::HudFacts hud;
    hud.kind = static_cast<std::int32_t>(kinds[rng.below(27)]);
    hud.raceMode = kamata::sim::checkedRaceMode(static_cast<std::int32_t>(modes[rng.below(12)]));
    g_mode = static_cast<std::int32_t>(hud.raceMode);
    const bool two = hud.raceMode == kamata::core::RaceMode::TwoPlayers;
    if (two) hud.kind = kamata::assets::kTwoPlayerHudKind;   // `0x251710` forces the kind in race mode 6
    hud.player = two ? static_cast<std::int32_t>(rng.below(2)) : 0;
    hud.timeLimit = rng.below(4) == 0 ? static_cast<std::int32_t>(rng.below(4) == 0 ? 0 : -1 * static_cast<std::int32_t>(rng.below(100))) : static_cast<std::int32_t>(rng.below(200000));
    hud.revs = static_cast<std::int32_t>(rng.below(4) == 0 ? rng.below(12000) : 500 + rng.below(8500));
    hud.carClass = static_cast<std::int32_t>(rng.below(14));
    hud.carVariant = static_cast<std::int32_t>(rng.below(3));
    hud.opponent = static_cast<std::int32_t>(rng.below(5));
    hud.rivals = hud.raceMode != kamata::core::RaceMode::Duel ? 0 : hud.opponent == 4 ? kamata::view::kMaxRivals : 1;
    const std::int32_t carCount = static_cast<std::int32_t>(rng.below(4) == 0 ? rng.below(100) : 14);
    hud.lapRowCount = static_cast<std::int32_t>(rng.below(6));
    hud.manual = static_cast<std::int32_t>(rng.below(2));
    hud.gear = static_cast<std::int32_t>(rng.below(8));
    hud.place = static_cast<std::int32_t>(rng.below(4) == 0 ? rng.below(100) : 1 + rng.below(14));
    hud.lap = static_cast<std::int32_t>(rng.below(4) == 0 ? rng.below(14) : 1 + rng.below(4));
    hud.lapThreshold = static_cast<std::int32_t>(rng.below(10));
    hud.shownSpeed = static_cast<std::int32_t>(rng.below(4) == 0 ? rng.below(5000) : rng.below(400));
    hud.lit = rng.coin();
    const auto time = [&] { return static_cast<std::int32_t>(rng.below(3) == 0 ? static_cast<std::int32_t>(rng.below(4)) - 1 : static_cast<std::int32_t>(rng.below(4000000))); };
    hud.bestLap = time();
    hud.total = time();
    hud.countdown = rng.below(4) == 0 ? -1 : time();
    for (auto& row : hud.lapRows) row = rng.below(3) == 0 ? hud.bestLap : time();

    put32(ram, b, static_cast<std::uint32_t>(hud.kind));
    put32(ram, b + 4, static_cast<std::uint32_t>(carCount));
    put32(ram, b + 0xC, static_cast<std::uint32_t>(hud.lapRowCount));
    put32(ram, b + kPanelAPointer, kSentinelA);
    put32(ram, b + kPanelBPointer, kSentinelB);
    put32(ram, kPacketCursor, kPacketScratch);   // the original appends a packet where this points; the snapshot's cursor is outside the RAM this machine models
    put32(ram, kPacketCursor + 4, kPacketScratch);
    put32(ram, kPacketBackdrop, kSentinelBackdrop);
    put32(ram, kPacketRace, kSentinelRace);
    put32(ram, kPacketRaceTwo, kSentinelRaceTwo);
    put32(ram, kRaceMode, static_cast<std::uint32_t>(hud.raceMode));
    put32(ram, kOpponent, static_cast<std::uint32_t>(hud.opponent));
    for (std::uint32_t k = 0; k < kamata::view::kMaxRivals; ++k) put32(ram, kComputerList + 4 * k, kRivalSentinel + 0x10u * k);
    put32(ram, kLapThreshold, static_cast<std::uint32_t>(hud.lapThreshold));
    put32(ram, a + 0, static_cast<std::uint32_t>(hud.manual));
    put32(ram, a + 4, static_cast<std::uint32_t>(hud.gear));
    put32(ram, a + 8, static_cast<std::uint32_t>(hud.place));
    put32(ram, a + 0xC, static_cast<std::uint32_t>(hud.shownSpeed));
    put32(ram, a + 0x20, static_cast<std::uint32_t>(hud.bestLap));
    put32(ram, a + 0x24, static_cast<std::uint32_t>(hud.total));
    put32(ram, a + 0x28, static_cast<std::uint32_t>(hud.countdown));
    for (std::uint32_t k = 0; k < 5; ++k) put32(ram, a + 0x2C + 4 * k, static_cast<std::uint32_t>(hud.lapRows[k]));
    put32(ram, car + 0x204, static_cast<std::uint32_t>(hud.lap));
    put32(ram, kNodeBits + 0xEE0u * static_cast<std::uint32_t>(hud.player), (get32(ram, kNodeBits + 0xEE0u * static_cast<std::uint32_t>(hud.player)) & ~2u) | (hud.lit ? 2u : 0u));
    put32(ram, a + 0x10, static_cast<std::uint32_t>(hud.revs));
    put32(ram, kTimeLimit, static_cast<std::uint32_t>(hud.timeLimit));
    for (std::uint32_t q = 0; q < 2; ++q) {   // the second player's records are the first's (the image holds one), and the two players' cars and menu words
      put32(ram, kRecordA + 4 * q, a);
      put32(ram, kRecordB + 4 * q, b);
      put32(ram, kLapCars + 4 * q, car);
      put32(ram, kCarWords + 0x70 * q, static_cast<std::uint32_t>(hud.carClass));
      put32(ram, kCarWords + 0x70 * q + 4, static_cast<std::uint32_t>(hud.carVariant));
    }

    kamata::render::hud::LayoutArt art{.speedDigitWidth = speedDigitWidth(hud.kind)};
    for (std::size_t k = 0; k + 2 < art.revBands.size(); ++k) art.revBands[k] = static_cast<std::int32_t>(get32(ram, kRevBands + 4 * static_cast<std::uint32_t>(k)));
    art.revBands[art.revBands.size() - 2] = kamata::assets::kRevBandWord24;   // the two immediates of `0x2524E0`
    art.revBands[art.revBands.size() - 1] = kamata::assets::kRevBandWord25;
    auto ours = kamata::render::hud::layoutHud(hud, carCount, art);
    if (!ours.ok()) {
      ++refused;
      continue;
    }
    g_log.clear();
    g_state.clear();
    if (two) {   // the frame's driver draws the timer panel, then the player's HUD (`0x218060`); its four rules across the screen are not these functions' (the unit test has them)
      machine.callFunction(0x217E78u, {static_cast<std::uint32_t>(hud.player)});
      ours.value.erase(std::remove_if(ours.value.begin(), ours.value.end(), [](const HudDraw& d) { return std::holds_alternative<draw::Stroke>(d); }), ours.value.end());
    }
    machine.callFunction(0x2538F0u, {static_cast<std::uint32_t>(hud.player)});
    ++compared;
    // The state: 0x258298(1) sets the HUD context (bilinear, alpha test, standard blend), 0x258080(0, ...) turns the alpha test off for the sprites, 0x258298(0) ends it.
    static const std::vector<StateCall> kExpectedState = {{0x258298u, {1, 0, 0, 0, 0, 0, 0, 0}}, {0x258080u, {}}, {0x258298u, {}}};
    static const std::vector<StateCall> kExpectedTwoState = {{0x258298u, {1, 0, 0, 0, 0, 0, 0, 0}}, {0x258298u, {}}, {0x258298u, {1, 0, 0, 0, 0, 0, 0, 0}}, {0x258080u, {}}, {0x258298u, {}}};   // the timer panel's, then the HUD's
    // Kind 0x13 first sets the HUD's own blend (standard) and test (greater than 0x40, the frame buffer only) again, before its pointer: the state the layer is already in.
    static const std::vector<StateCall> kExpectedRevDigitsState = {{0x258298u, {1, 0, 0, 0, 0, 0, 0, 0}}, {0x2581B8u, {0, 1, 0, 1, 0, 0, 0, 0}}, {0x258080u, {1, 6, 0x40, 1, 0, 0, 1, 2}}, {0x258080u, {}}, {0x258298u, {}}};
    const bool sameState = g_state == (two ? kExpectedTwoState : hud.kind == 0x13 ? kExpectedRevDigitsState : kExpectedState);
    if (!sameState) {
      if (stateDiffering++ == 0) {
        for (const StateCall& s : g_state) {
          std::printf("state call %x:", s.function);
          for (const std::uint32_t a : s.arguments) std::printf(" %x", a);
          std::printf("\n");
        }
      }
    }
    const bool same = g_log == ours.value;
    if (!same) ++differing;
    if (!same && printed++ < 3) {
      std::printf("iteration %u (seed %llu): kind %d mode %d: %zu calls generated, %zu ours\n", n, static_cast<unsigned long long>(seed), hud.kind, hud.raceMode, g_log.size(), ours.value.size());
      const std::size_t most = std::max(g_log.size(), ours.value.size());
      unsigned shown = 0;
      for (std::size_t k = 0; k < most && shown < 6; ++k) {
        const std::string theirs = k < g_log.size() ? describe(g_log[k]) : "-";
        const std::string mine = k < ours.value.size() ? describe(ours.value[k]) : "-";
        if (theirs != mine || (k < g_log.size() && k < ours.value.size() && g_log[k] != ours.value[k])) {
          std::printf("  %zu generated %s | ours %s\n", k, theirs.c_str(), mine.c_str());
          ++shown;
        }
      }
    }
  }
  std::printf("%u runs compared (%u refused by the layout): %u with different calls, %u with a state other than the one assumed, %u calls the layout never makes, %u violations\n", compared, refused, differing, stateDiffering, g_unexpected,
              machine.violations().count);
  if (machine.violations().count != 0) std::printf("first violation: %s at %08x\n", machine.violations().first_what ? machine.violations().first_what : "?", machine.violations().first_address);
  return (differing != 0 || stateDiffering != 0 || g_unexpected != 0 || machine.violations().count != 0 || compared == 0) ? 1 : 0;
}
