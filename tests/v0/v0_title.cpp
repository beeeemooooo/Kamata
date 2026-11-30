// V0 for the title's state machine (src/ui/title/title_machine, docs/behaviour/title-screen.md 2.5): Fukami's generated `0x24EBB8` compiled in place and run under Kamata's execution layer (tests/v0/ee)
// with its callees replaced by stubs that answer from a fuzzed sequence and log what they were asked, against `ui::TitleMachine` driven by services that give the same answers. Built only with -DKAMATA_FUKAMI_DIR.
//
// Compared after every tick: the five words of the title's record (state, sub-mode, counter, animation counter), the library's toggle word and the build's started word (gp - 0x6958), and the ordered
// log of the calls the handler made (the bank's load, the fade, the attract script, the release of the bank, the two sound cues, and the picture function with its argument). A sequence stops at the tick
// in which the machine leaves for the demo's load (state 3) or the attract script (state 2): the handler goes on there with code that belongs to the screens that follow (docs 2.4), which the port does not have.
// Not run: the second block's states 2 and 3 (the attract script's per-tick body, the race's load), by that design; the handler's display words written in state 0 (nothing reads them in the port).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "ps2_runtime_macros.h"  // Kamata's layer, tests/v0/ee

#include "ui/title/title_machine.h"
#include "v0.h"

void sub_0024EBB8_0x24ebb8(uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);

namespace {

using namespace kamata;
using namespace kamata::v0;

PS2Runtime g_rt;
int g_failed = 0;
std::uint64_t g_checks = 0;
std::uint64_t g_exits[4] = {0, 0, 0, 0};   // how the sequences ended: none, menus, demo, attract (the cover of the check)
std::uint64_t g_startFades = 0;           // ticks in which the Start fade ran

constexpr std::uint32_t kGp = 0x00400000u;
constexpr std::uint32_t kRecord = 0x01E30800u;   // the title's record
constexpr std::uint32_t kPad = 0x003683A0u;
constexpr std::uint32_t kToggle = kGp - 0x695Cu;
constexpr std::uint32_t kBuilding = kGp - 0x6958u;

enum class Call : std::uint32_t { Bank = 1, Fade, Attract, Release, StartCue, CounterCue, Picture };

struct Entry {
  Call call;
  std::uint32_t arg;
  bool operator==(const Entry& o) const { return call == o.call && arg == o.arg; }
};

// The answers of the stubs, a pure function of the sequence's seed and the number of the call of that kind: the port's services read the same ones.
struct Answers {
  std::uint32_t bankNum = 0, fadeNum = 0;
  Rng rng{1};
  unsigned bankProb = 4, fadeProb = 8;   // one in N
  bool bank() { ++bankNum; return rng.below(bankProb) == 0; }
  bool fade() { ++fadeNum; return rng.below(fadeProb) == 0; }
};

Answers* g_answers = nullptr;
std::vector<Entry>* g_log = nullptr;

void ret(R5900Context* ctx, std::uint32_t v) { SET_GPR_U32(ctx, 2, v); }

}  // namespace

// ---- the stubs: the callees of 0x24EBB8, with the generated functions' names and signature ------------------------------------------------------------------------------------------------
void sub_00259E30_0x259e30(uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log->push_back({Call::Fade, 0});
  ret(ctx, g_answers->fade() ? 1u : 0u);
}
void sub_0029A018_0x29a018(uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log->push_back({Call::Bank, 0});
  ret(ctx, g_answers->bank() ? 1u : 0u);
}
void sub_0023DC98_0x23dc98(uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_log->push_back({Call::Attract, 0});
  ret(ctx, 0);   // state 2 is never reached in a compared tick
}
void sub_0029A0C0_0x29a0c0(uint8_t*, R5900Context*, PS2Runtime*) { g_log->push_back({Call::Release, 0}); }
void sub_002A0440_0x2a0440(uint8_t*, R5900Context* ctx, PS2Runtime*) {
  const std::uint32_t cue = GPR_U32(ctx, 4);
  g_log->push_back({cue == 2 ? Call::StartCue : Call::CounterCue, cue});
}
void sub_0024A030_0x24a030(uint8_t*, R5900Context* ctx, PS2Runtime*) { g_log->push_back({Call::Picture, GPR_U32(ctx, 4)}); }
// The callees of the states the port does not have (its calls are never reached in a compared tick).
void sub_00245A88_0x245a88(uint8_t*, R5900Context*, PS2Runtime*) {}
void sub_00293408_0x293408(uint8_t*, R5900Context*, PS2Runtime*) {}
void sub_0022CB28_0x22cb28(uint8_t*, R5900Context*, PS2Runtime*) {}
void sub_002C0938_0x2c0938(uint8_t*, R5900Context*, PS2Runtime*) {}
void sub_0022C298_0x22c298(uint8_t*, R5900Context*, PS2Runtime*) {}
void sub_00217628_0x217628(uint8_t*, R5900Context*, PS2Runtime*) {}
void sub_0029A5F8_0x29a5f8(uint8_t*, R5900Context*, PS2Runtime*) {}
void sub_00217678_0x217678(uint8_t*, R5900Context* ctx, PS2Runtime*) { ret(ctx, 0); }
void sub_00217668_0x217668(uint8_t*, R5900Context* ctx, PS2Runtime*) { ret(ctx, 0); }
void sub_002D5ED0_0x2d5ed0(uint8_t*, R5900Context*, PS2Runtime*) {}

namespace {

// The port's services: the same answers, logged the same way.
class PortServices final : public ui::TitleServices {
 public:
  bool bankReady() override { g_log->push_back({Call::Bank, 0}); return g_answers->bank(); }
  bool fadeDone() override { g_log->push_back({Call::Fade, 0}); return g_answers->fade(); }
};

void expect(bool ok, const char* what, std::uint64_t sequence, std::uint32_t tick) {
  ++g_checks;
  if (!ok && g_failed < 20) std::printf("FAIL sequence %llu tick %u: %s\n", static_cast<unsigned long long>(sequence), tick, what);
  if (!ok) ++g_failed;
}

void sequence(std::uint64_t seed, std::uint64_t index) {
  Rng rng(seed);
  const unsigned startOneIn = (index % 3 == 0) ? 0 : (index % 3 == 1 ? 400 : 40);   // never, rarely, often
  const bool toggleStart = rng.coin();
  GuestMem mem;
  std::memset(mem.base() + kRecord, 0, 0x60);
  std::memset(mem.base() + (kGp - 0x7000u), 0, 0x7000u);
  mem.write32(kToggle, toggleStart ? 1u : 0u);

  std::vector<Entry> refLog, portLog;
  Answers refAnswers, portAnswers;
  const std::uint64_t answerSeed = rng.u64();
  refAnswers.rng = Rng(answerSeed);
  portAnswers.rng = Rng(answerSeed);
  const unsigned bankProb = 1 + rng.below(12), fadeProb = 1 + rng.below(24);
  for (Answers* a : {&refAnswers, &portAnswers}) {
    a->bankProb = bankProb;
    a->fadeProb = fadeProb;
  }
  ui::TitleMachine machine(toggleStart);
  PortServices services;

  for (std::uint32_t tick = 0; tick < 1500; ++tick) {
    const bool start = startOneIn != 0 && rng.below(startOneIn) == 0;
    mem.write32(kPad, start ? (0x800u | (rng.u32() & 0xF7FFu)) : (rng.u32() & 0xF7FFu));
    refLog.clear();
    portLog.clear();
    g_answers = &refAnswers;
    g_log = &refLog;
    R5900Context ctx;
    SET_GPR_U32(&ctx, 28, kGp);
    SET_GPR_U32(&ctx, 29, 0x00280000u);
    SET_GPR_U32(&ctx, 31, 0x21DFBCu);
    sub_0024EBB8_0x24ebb8(mem.base(), &ctx, &g_rt);

    g_answers = &portAnswers;
    g_log = &portLog;
    const ui::TitleStepResult result = machine.step(start, services);
    if (result.pictureDrawn) portLog.push_back({Call::Picture, machine.counter()});
    // The sounds come out in the game's order within a tick: the release first (the time-out), then the leaving, the cue at 200 last; the log of the reference holds them with the calls; the port's
    // sounds are put at the place the game made them by comparing the two logs without the calls that carry no state, in the sounds' own order.
    std::vector<Entry> refCalls, portCalls, refSounds, portSounds;
    for (const Entry& e : refLog) (e.call == Call::Release || e.call == Call::StartCue || e.call == Call::CounterCue ? refSounds : refCalls).push_back(e);
    for (const Entry& e : portLog) portCalls.push_back(e);
    for (const view::TitleSound s : result.sounds) {
      portSounds.push_back({s == view::TitleSound::Release ? Call::Release : (s == view::TitleSound::StartCue ? Call::StartCue : Call::CounterCue),
                            s == view::TitleSound::StartCue ? 2u : (s == view::TitleSound::CounterCue ? 0x61u : 0u)});
    }
    expect(refCalls == portCalls, "the calls the handler made", index, tick);
    expect(refSounds == portSounds, "the sounds it asked for", index, tick);
    expect(mem.read32(kRecord + 0x04) == static_cast<std::uint32_t>(machine.state()), "state", index, tick);
    expect(mem.read32(kRecord + 0x28) == static_cast<std::uint32_t>(machine.subMode()), "sub-mode", index, tick);
    expect(mem.read32(kRecord + 0x1C) == machine.counter(), "counter", index, tick);
    expect(mem.read32(kToggle) == (machine.attractNext() ? 1u : 0u), "toggle", index, tick);
    expect(mem.read32(kBuilding) == (machine.building() ? 1u : 0u), "build word", index, tick);
    if (g_failed > 0) return;
    if (machine.subMode() == ui::TitleSubMode::StartFade) ++g_startFades;
    if (result.exit == view::TitleExit::Menus) ++g_exits[1];
    if (result.exit == view::TitleExit::Demo || result.exit == view::TitleExit::Attract) {
      ++g_exits[result.exit == view::TitleExit::Demo ? 2 : 3];
      expect(result.exit == view::TitleExit::Demo ? mem.read32(kRecord + 0x04) == 3u : mem.read32(kRecord + 0x04) == 2u, "exit state", index, tick);
      return;
    }
  }
}

}  // namespace

int main() {
  const std::uint64_t sequences = 4000;
  for (std::uint64_t i = 0; i < sequences; ++i) sequence(0x71713000u + i * 7919u, i);
  std::printf("v0_title: %llu comparisons over %llu sequences, %d failed\n", static_cast<unsigned long long>(g_checks), static_cast<unsigned long long>(sequences), g_failed);
  std::printf("cover: %llu menus exits, %llu demo exits, %llu attract exits, %llu ticks of the Start fade\n", static_cast<unsigned long long>(g_exits[1]), static_cast<unsigned long long>(g_exits[2]),
              static_cast<unsigned long long>(g_exits[3]), static_cast<unsigned long long>(g_startFades));
  std::printf("violations of the layer: %u\n", g_rt.violations.count);
  return g_failed == 0 && g_rt.violations.count == 0 ? 0 : 1;
}
