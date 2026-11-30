// V0 for the HUD driver (src/sim/hud_driver.cpp, docs/behaviour/hud.md 3): the generated `0x218060` against `sim::stepHud` over a real image whose HUD-relevant words are
// fuzzed. The generated function runs on the machine of the oracle's entry snapshot with a recorder in place of every callee that draws or asks for a sound (the
// calls are the comparison, in the order they are made) and its own `0x2D2C40` (the float to int the shown speed and the revs go through); the port runs over the
// state the loader reads from the same memory. Compared: the call lists, and the race record after (the sign timers and the hold counters are what the driver writes).
//
//   v0_hud_driver <tree.kotr> [--iterations N] [--seed S]
//
// Skipped (77) without the snapshot. The words fuzzed are the driver's inputs (the race mode, the game mode, the limits and signs, the lap table, the player's car); the
// pad the driver also feeds is made not ready, because that half is not ported (the rumble is the host's).
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "oracle_import/oracle_tree.h"
#include "sim/bound_support.h"
#include "sim/hud_driver.h"
#include "sim_data_load.h"
#include "sim_image.h"
#include "tree_machine.h"
#include "v0.h"

extern "C++" {
void sub_00218060_0x218060(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);

// The generated driver names its callees in a branch it takes only when the registry lacks one; every one is registered below, so these only satisfy the linker.
#define KAMATA_HUD_LINK_STUB(name)   void name(std::uint8_t*, R5900Context*, PS2Runtime*) { std::abort(); }
KAMATA_HUD_LINK_STUB(sub_0020F728_0x20f728)
KAMATA_HUD_LINK_STUB(sub_0021F980_0x21f980)   // (the timer panel 0x217E78 is in the library now: its callees)
KAMATA_HUD_LINK_STUB(sub_00252CC0_0x252cc0)
KAMATA_HUD_LINK_STUB(sub_00252E50_0x252e50)
KAMATA_HUD_LINK_STUB(sub_00258298_0x258298)
KAMATA_HUD_LINK_STUB(sub_00251DD0_0x251dd0)
KAMATA_HUD_LINK_STUB(sub_00251E08_0x251e08)
KAMATA_HUD_LINK_STUB(sub_00251E20_0x251e20)
KAMATA_HUD_LINK_STUB(sub_002538F0_0x2538f0)
KAMATA_HUD_LINK_STUB(sub_00254870_0x254870)
KAMATA_HUD_LINK_STUB(sub_00255E80_0x255e80)
KAMATA_HUD_LINK_STUB(sub_002564E0_0x2564e0)
KAMATA_HUD_LINK_STUB(sub_00257320_0x257320)
KAMATA_HUD_LINK_STUB(sub_002573E0_0x2573e0)
KAMATA_HUD_LINK_STUB(sub_00258048_0x258048)
KAMATA_HUD_LINK_STUB(sub_00259920_0x259920)
KAMATA_HUD_LINK_STUB(sub_002963F0_0x2963f0)
KAMATA_HUD_LINK_STUB(sub_002A0440_0x2a0440)
#undef KAMATA_HUD_LINK_STUB
}

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;
namespace call = kamata::sim::hud_call;
using kamata::sim::HudEvent;
using kamata::v0::Rng;

constexpr int kExitSkip = 77;

// The words the driver reads (the hub at 0x01DBFCE0, docs/behaviour/race-fields.tsv, and the car's record).
constexpr std::uint32_t kHub = 0x1DBFCE0u;
constexpr std::uint32_t kRaceMode = kHub + 0x0, kCheckpointRace = kHub + 0x14, kLapThreshold = kHub + 0x2C, kLapRows = kHub + 0x30, kPlayerList = kHub + 0x38, kPlayerCount = kHub + 0xAC;
constexpr std::uint32_t kWorldCount = kHub + 0x45C, kGameMode = kHub + 0x460, kLapSums = kHub + 0xCAC, kBestLap = kHub + 0xCB4;
constexpr std::uint32_t kLapMilliseconds = kHub + 0x614, kSectionSpans = kHub + 0x7BC, kSignTimers = kHub + 0xCD4, kTimeLimit = kHub + 0xD34, kTimeShown = kHub + 0xD38;
constexpr std::uint32_t kHudHold = kHub + 0xD40, kPadReady = 0x368394u;
constexpr std::uint32_t kCarLap = 0x204, kCarStanding = 0x208, kCarRank = 0xC64, kCarSpeed = 0xCA4, kCarManual = 0xCEC, kCarGear = 0xCF8, kCarRevs = 0xD14;

std::vector<HudEvent> g_log;
std::vector<std::int32_t> g_voices;   // the pans of the voice starts the generated driver makes (0x2963F0 and 0x2A0440), in order
unsigned g_unexpected = 0;

std::int32_t argument(R5900Context* ctx, unsigned n) { return static_cast<std::int32_t>(GPR_U32(ctx, 4 + n)); }
void giveBack(R5900Context* ctx) { ctx->pc = GPR_U32(ctx, 31); }

void recordDynamics(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log.push_back(call::Dynamics{argument(ctx, 0), argument(ctx, 1), argument(ctx, 2), argument(ctx, 3), argument(ctx, 4)});
  giveBack(ctx);
}
void recordPlace(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log.push_back(call::Place{argument(ctx, 0), argument(ctx, 1)});
  giveBack(ctx);
}
// 0x251DD0(code, value): the record in the top byte, the slot the sum of the next byte (signed) and the low byte (signed), as the original reads them.
void recordSlot(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  const std::uint32_t code = GPR_U32(ctx, 4);
  const std::int32_t record = static_cast<std::int32_t>(code >> 24);
  const std::int32_t slot = (static_cast<std::int32_t>(code << 8) >> 24) + static_cast<std::int8_t>(code & 0xFFu);
  g_log.push_back(call::Slot{record, slot, argument(ctx, 1)});
  giveBack(ctx);
}
void recordMessage(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log.push_back(call::Message{argument(ctx, 0)});
  giveBack(ctx);
}
void recordBanner(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log.push_back(call::Banner{argument(ctx, 0), argument(ctx, 1), argument(ctx, 2)});
  giveBack(ctx);
}
void recordPlayer(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log.push_back(call::Player{argument(ctx, 0)});
  giveBack(ctx);
}
void recordResults(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log.push_back(call::Results{argument(ctx, 0)});
  giveBack(ctx);
}
// 0x2963F0(6, -1, 48000, pan, 1, 0, 0): the pan is the fourth argument. 0x2A0440 (the time sign's) starts the same voice with the middle pan.
void recordCue(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_voices.push_back(argument(ctx, 3));
  giveBack(ctx);
}
void recordSting(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_voices.push_back(kamata::sim::kVoiceTimeSign);
  giveBack(ctx);
}

// The port's callee: the same pans, in order.
struct PortVoices {
  std::vector<std::int32_t> pans;
  void startSignVoice(std::int32_t pan) { pans.push_back(pan); }
};
// What the driver calls that the port does not make: the colour table, the line draw and the two-player overlay (race mode 6) and the rumble. Calling one is
// logged as unexpected; the rumble check `0x20F728` answers "none" (v0 = 0).
void unexpected(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  ++g_unexpected;
  SET_GPR_U32(ctx, 2, 0);
  giveBack(ctx);
}
void answerNone(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  SET_GPR_U32(ctx, 2, 0);
  SET_GPR_U32(ctx, 3, 0);
  giveBack(ctx);
}

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

void put32(std::span<std::uint8_t> ram, std::uint32_t address, std::uint32_t value) { std::memcpy(ram.data() + address, &value, 4); }
std::uint32_t get32(std::span<const std::uint8_t> ram, std::uint32_t address) {
  std::uint32_t value = 0;
  std::memcpy(&value, ram.data() + address, 4);
  return value;
}

template <std::size_t N>
std::uint32_t pick(Rng& rng, const std::uint32_t (&values)[N]) { return values[rng.below(N)]; }

// A float word for the shown speed and the revs: the ends of the conversion's range, its edges around 1, the specials and a plain value.
std::uint32_t floatWord(Rng& rng) {
  switch (rng.below(10)) {
    case 0: return 0x7FC00000u;                                       // NaN
    case 1: return rng.coin() ? 0x7F800000u : 0xFF800000u;            // the infinities
    case 2: return rng.coin() ? 0x4F000000u : 0xCF000000u;            // 2^31, -2^31
    case 3: return rng.coin() ? 0x4EFFFFFFu : 0xCEFFFFFFu;            // just inside the range
    case 4: return rng.coin() ? 0x3F7FFFFFu : 0xBF7FFFFFu;            // just under 1
    case 5: return rng.u32();                                         // any pattern (denormals, huge values)
    default: return std::bit_cast<std::uint32_t>(static_cast<float>(static_cast<std::int32_t>(rng.below(400000)) - 1000) / 7.0f);
  }
}

void fuzzWords(std::span<std::uint8_t> ram, Rng& rng) {
  static const std::uint32_t modes[] = {0, 0, 0, 1, 2, 3, 4, 5};   // race mode 6 is refused by the port, 8 has no HUD driver
  static const std::uint32_t gameModes[] = {0xFFFFFFFFu, 0, 1, 2, 3, 3, 3, 4, 5, 6};
  static const std::uint32_t limits[] = {0, 0, 1, 500, 0xE10, 0xE11, 0xE12, 34000, 0xFFFFFFF0u};
  static const std::uint32_t signs[] = {0, 0, 1, 0x167, 0x168, 0x168, 0x100, 0xFFFFFFFFu, 0xFFFFFF00u};
  static const std::uint32_t holds[] = {0, 0, 0, 1, 0xEF, 0xF0, 0xF1, 5000};
  put32(ram, kRaceMode, pick(rng, modes));
  put32(ram, kCheckpointRace, rng.below(5) == 0 ? 1u : 0u);
  const std::uint32_t laps = rng.below(12);
  put32(ram, kLapThreshold, laps);
  put32(ram, kLapRows, laps < 6 ? laps : 5u);  // the laps, at most 5: what the set-up makes of them (0x213C18), written here on its own
  put32(ram, kPlayerCount, rng.below(12) == 0 ? 0u : 1u);
  put32(ram, kGameMode, pick(rng, gameModes));
  put32(ram, kWorldCount, rng.u32());
  put32(ram, kLapSums, rng.u32());
  put32(ram, kTimeLimit, pick(rng, limits));
  put32(ram, kTimeShown, rng.u32());
  put32(ram, kHudHold, pick(rng, holds));
  put32(ram, kHudHold + 4, pick(rng, holds));
  put32(ram, kPadReady, 0);
  for (std::uint32_t n : {0u, 1u, 4u, 5u}) put32(ram, kSignTimers + 4 * n, pick(rng, signs));
  const std::uint32_t best = rng.below(100000);
  put32(ram, kBestLap, best);
  for (std::uint32_t n = 0; n < 100; ++n) put32(ram, kLapMilliseconds + 4 * n, rng.below(3) == 0 ? best : rng.below(120000));
  for (std::uint32_t n = 0; n < 3; ++n) put32(ram, kSectionSpans + 4 * n, rng.u32());
  const std::uint32_t car = get32(ram, kPlayerList);
  static const std::uint32_t carLaps[] = {0xFFFFFFFFu, 0, 1, 1, 2, 3, 4, 5, 6, 7, 11};
  put32(ram, car + kCarLap, pick(rng, carLaps));
  put32(ram, car + kCarStanding, rng.below(6));
  put32(ram, car + kCarRank, rng.below(15));
  put32(ram, car + kCarSpeed, floatWord(rng));
  put32(ram, car + kCarRevs, floatWord(rng));
  put32(ram, car + kCarGear, rng.below(8));
  put32(ram, car + kCarManual, rng.below(3));
}

std::string describe(const HudEvent& event) {
  const kamata::sim::HudEventWords e = kamata::sim::flatten(event);
  char text[96];
  std::snprintf(text, sizeof text, "{%u %d %d %d %d %d}", static_cast<unsigned>(e.call), e.a, e.b, e.c, e.d, e.e);
  return text;
}

}  // namespace

int main(int argc, char** argv) {
  const char* path = nullptr;
  unsigned iterations = 20000;
  std::uint64_t seed = 0x48554421ull;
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
  std::vector<std::string> loaderErrors;
  const auto data = kamata::v1::loadData({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);

  machine.registerFunction(0x218060u, &sub_00218060_0x218060);
  machine.registerFunction(0x251E20u, &recordDynamics);
  machine.registerFunction(0x251E08u, &recordPlace);
  machine.registerFunction(0x251DD0u, &recordSlot);
  machine.registerFunction(0x255E80u, &recordMessage);
  machine.registerFunction(0x254870u, &recordBanner);
  machine.registerFunction(0x2538F0u, &recordPlayer);
  machine.registerFunction(0x2564E0u, &recordResults);
  machine.registerFunction(0x2963F0u, &recordCue);
  machine.registerFunction(0x2A0440u, &recordSting);
  machine.registerFunction(0x20F728u, &answerNone);
  for (const std::uint32_t address : {0x258048u, 0x259920u, 0x217E78u, 0x2573E0u, 0x257320u}) machine.registerFunction(address, &unexpected);

  Rng rng(seed);
  unsigned compared = 0, refused = 0, eventDiffs = 0, raceDiffs = 0, eventsTotal = 0, printed = 0;
  for (unsigned n = 0; n < iterations; ++n) {
    std::memcpy(machine.mutableRam().data(), baseRam.data(), baseRam.size());
    std::memcpy(machine.mutableScratchpad().data(), baseScratch.data(), baseScratch.size());
    fuzzWords(machine.mutableRam(), rng);
    const std::uint32_t car = get32(machine.ram(), kPlayerList);
    auto ours = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
    auto ourData = std::make_unique<kamata::sim::SimData>(*data);
    ourData->carBodies[kamata::sim::poolIndexOfRef(ours->race.playerList[0])].manual = get32(machine.ram(), car + kCarManual);

    kamata::sim::Events events;
    PortVoices portVoices;
    bool refusedHere = false;
    try {
      kamata::sim::stepHud(*ours, *ourData, events, portVoices);
    } catch (const kamata::sim::SimFault&) {
      refusedHere = true;
      ++refused;
    }
    if (refusedHere) continue;

    g_log.clear();
    g_voices.clear();
    machine.callFunction(0x218060u, {});
    const auto reference = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
    ++compared;
    eventsTotal += static_cast<unsigned>(g_log.size() + g_voices.size());
    const bool sameEvents = g_log == events.hud && g_voices == portVoices.pans;
    const bool sameRace = std::memcmp(&reference->race, &ours->race, sizeof reference->race) == 0;
    if (!sameEvents) ++eventDiffs;
    if (!sameRace) ++raceDiffs;
    if ((!sameEvents || !sameRace) && printed++ < 3) {
      std::printf("iteration %u (seed %llu): %s%s\n", n, static_cast<unsigned long long>(seed), sameEvents ? "" : "the calls differ ", sameRace ? "" : "the race record differs");
      const std::size_t most = std::max(g_log.size(), events.hud.size());
      for (std::size_t k = 0; k < most; ++k) {
        const std::string theirs = k < g_log.size() ? describe(g_log[k]) : "-";
        const std::string mine = k < events.hud.size() ? describe(events.hud[k]) : "-";
        std::printf("  %zu generated %s port %s%s\n", k, theirs.c_str(), mine.c_str(), theirs == mine ? "" : "   <--");
      }
    }
  }
  std::printf("%u runs compared (%u refused by the port, %u calls in all): %u with different calls, %u with a different race record, %u calls the port never makes, %u violations\n",
              compared, refused, eventsTotal, eventDiffs, raceDiffs, g_unexpected, machine.violations().count);
  return (eventDiffs != 0 || raceDiffs != 0 || g_unexpected != 0 || machine.violations().count != 0 || compared == 0) ? 1 : 0;
}
