// V0 for the streamed slots (src/sim/sound_stream.h, docs/behaviour/streams.md): the generated callbacks of the driver (the refill `0x297288`, the prepared `0x297908`, the finished
// `0x297858`, with the lookup `0x2971A0` and the voice release `0x2967B0`) and the channel functions the tree calls (`0x297F70`, which lives in `0x297CC0`, and `0x298668`, in `0x298390`)
// against the port over a real image whose stream records are fuzzed: the three slots (open or not, a clip or a disc stream, the pages, the cursors and the halves of the buffer), the page
// addresses the driver was last given, the disc reads' state, the silence token, the voices' keys. Compared:
//   - the state the port leaves (`compareWholeStates`) against the state loaded from the image the generated function left;
//   - the disc reads the original asks for (its stand-in of `0x298088` records them) against the ones the port's hook is given, one by one;
//   - the events: a clip restart and a stop make one event each, the end of a clip a stop; and that neither side refused anything.
// What stands in for the rest: the flush of the data cache and the driver record's send (nothing), the appender of the driver's commands (counted: the prepared callback asks for the start),
// the read of the disc (recorded: it is accepted as the program takes every read; the game's deferred case needs the CD driver to be busy and is not made). The fuzz keeps the lock mask
// zero (the original sets it for a start's duration, which a program with no callback inside a start does not have), the clips in the sound memory (no clip from the game's memory:
// streams.md 4) and a slot's voice number at 47 less its place.
//
//   v0_sound_streams <tree.kotr> [--iterations N] [--seed S]
//
// Exit 0 when every iteration is equal, 1 when not, 2 on an error, 77 without the snapshot.
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "oracle_import/oracle_tree.h"
#include "sim/sim_data.h"
#include "sim/sound_channel_stage.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sound_stream.h"
#include "sim/sound_stream_callbacks.h"
#include "sim/race_music_stage.h"
#include "sim/sound_stream_flow.h"
#include "sim/sound_stream_setup.h"
#include "sim/sound_voice_stop.h"
#include "sim/state_sound_tables.h"
#include "sim_image.h"
#include "state_compare.h"
#include "tree_machine.h"
#include "v0.h"

extern "C++" {
void sub_00297288_0x297288(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00297908_0x297908(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00297858_0x297858(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002971A0_0x2971a0(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002967B0_0x2967b0(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00297CC0_0x297cc0(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00298390_0x298390(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002981D8_0x2981d8(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002982F8_0x2982f8(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00298348_0x298348(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00297C88_0x297c88(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00292FE0_0x292fe0(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00293000_0x293000(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00294D20_0x294d20(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002A1010_0x2a1010(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002A1118_0x2a1118(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002A12F0_0x2a12f0(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002A1360_0x2a1360(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002A13A0_0x2a13a0(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00297008_0x297008(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00297180_0x297180(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002971F8_0x2971f8(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00297C38_0x297c38(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00297C70_0x297c70(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00298B40_0x298b40(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00298C38_0x298c38(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00298E40_0x298e40(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00298F28_0x298f28(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002A0E48_0x2a0e48(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_002965D8_0x2965d8(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00294C78_0x294c78(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00212118_0x212118(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00299438_0x299438(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_0029A3F0_0x29a3f0(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);

// The callees the generated code names in the branches these tests do not take: every one the tests take is registered below, so these only satisfy the linker.
#define KAMATA_STREAM_LINK_STUB(name)   void name(std::uint8_t*, R5900Context*, PS2Runtime*) { std::abort(); }
KAMATA_STREAM_LINK_STUB(sub_00294000_0x294000)
KAMATA_STREAM_LINK_STUB(sub_00294880_0x294880)
KAMATA_STREAM_LINK_STUB(sub_00296848_0x296848)
KAMATA_STREAM_LINK_STUB(sub_00296FC0_0x296fc0)
KAMATA_STREAM_LINK_STUB(sub_00298EB0_0x298eb0)
KAMATA_STREAM_LINK_STUB(sub_00214738_0x214738)
KAMATA_STREAM_LINK_STUB(sub_00298088_0x298088)
KAMATA_STREAM_LINK_STUB(sub_002A2910_0x2a2910)
KAMATA_STREAM_LINK_STUB(sub_002DC780_0x2dc780)
KAMATA_STREAM_LINK_STUB(sub_002C5AC0_0x2c5ac0)
KAMATA_STREAM_LINK_STUB(sub_002C5F40_0x2c5f40)
#undef KAMATA_STREAM_LINK_STUB
}

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;
using kamata::v0::Rng;

constexpr int kExitSkip = 77;
constexpr std::uint32_t kGp = kamata::v1::image_layout::kGlobalPointer;
constexpr std::uint32_t kToken = kGp - 0x5624, kLock = 0x33435C, kDiscRead = 0x334370, kCore = 0x334C04, kRecordPointer = 0x334C00;
constexpr std::uint32_t kVoices = 0x1D72570, kVoiceStride = 0x70, kRamps = 0x1D73AD0, kPanTable = 0x310958;

kamata::v1::TreeMachine* g_machine = nullptr;
struct DiscRead {
  std::uint32_t destination, sector, pages, half;
};
std::vector<DiscRead> g_reads;
unsigned g_commands = 0, g_unexpected = 0;

void giveBack(R5900Context* ctx) { ctx->pc = GPR_U32(ctx, 31); }
void nothing(std::uint8_t*, R5900Context* ctx, PS2Runtime*) { giveBack(ctx); }
void unexpected(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  ++g_unexpected;
  giveBack(ctx);
}
void countCommand(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  ++g_commands;
  giveBack(ctx);
}
// The driver's call `0x2C5AC0(1, number, ...)`: counted; for the voices' select (2) and key (5) calls the core and the mask are kept, which the stop-all's masks are compared by.
unsigned g_driverCalls = 0, g_flushes = 0;
std::uint32_t g_core = 0;
std::vector<std::uint32_t> g_keyMasks;  // by core, in the order of the calls
void driverCall(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  ++g_driverCalls;
  if (GPR_U32(ctx, 5) == 2) g_core = GPR_U32(ctx, 6);
  if (GPR_U32(ctx, 5) == 5) g_keyMasks.push_back(GPR_U32(ctx, 7));
  giveBack(ctx);
}
// The flush `0x294000` a mode switch runs first: counted (its effect on the state is the flush's, which v0_sound_flush checks).
void flushStandIn(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  ++g_flushes;
  giveBack(ctx);
}

// The music and ramp calls the mode machine 0x212118 makes, recorded in order as text ("go", "stop", "start <id> <flag>", "raise <ramp> <frames>"); what else it calls (the clutches,
// the clip request, the draw) does nothing here, and the results' fades are not ported (race_music_stage.h).
std::vector<std::string> g_musicCalls;
void recordGo(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_musicCalls.push_back("go");
  giveBack(ctx);
}
void recordStop(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_musicCalls.push_back("stop");
  giveBack(ctx);
}
void recordRaise(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_musicCalls.push_back("raise " + std::to_string(static_cast<std::int32_t>(GPR_U32(ctx, 4))) + " " + std::to_string(static_cast<std::int32_t>(GPR_U32(ctx, 5))));
  giveBack(ctx);
}
void recordStart(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  g_musicCalls.push_back("start " + std::to_string(static_cast<std::int32_t>(GPR_U32(ctx, 4))) + " " + std::to_string(GPR_U32(ctx, 5)));
  giveBack(ctx);
}

// The DMA of a block into the sound memory (0x297008, over the SIF's 0x2DC780) and the wait for it (0x296FC0): the machine's, not carried; the function that starts one is given a
// transfer number.
void dmaStandIn(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  SET_GPR_U32(ctx, 2, 1);
  giveBack(ctx);
}
// 0x298088 as the program has it: the read is asked and taken, the half's word says it is under way.
void takeRead(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) {
  g_reads.push_back({GPR_U32(ctx, 4), GPR_U32(ctx, 5), GPR_U32(ctx, 6), GPR_U32(ctx, 7)});
  runtime->guestStore<std::uint32_t>(rdram, kDiscRead + 4 * GPR_U32(ctx, 7), 0xFFFFFFFFu);
  SET_GPR_U32(ctx, 2, 0);
  giveBack(ctx);
}

std::uint32_t get32(std::span<const std::uint8_t> ram, std::uint32_t address) {
  std::uint32_t value = 0;
  std::memcpy(&value, ram.data() + address, 4);
  return value;
}
void put32(std::span<std::uint8_t> ram, std::uint32_t address, std::uint32_t value) { std::memcpy(ram.data() + address, &value, 4); }
void put16(std::span<std::uint8_t> ram, std::uint32_t address, std::uint32_t value) {
  const std::uint16_t half = static_cast<std::uint16_t>(value);
  std::memcpy(ram.data() + address, &half, 2);
}

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

std::uint32_t pickLevel(Rng& rng) {
  static const std::uint32_t levels[] = {0xFFFF, 0x7D00, 0xC340, 0, 0x1234, 0x8000, 0xA4E4};
  return rng.below(4) == 0 ? rng.u32() & 0xFFFF : levels[rng.below(7)];
}

// The words the flow's calls work from: the stream id, the buffer, the options' levels, the pair's slot numbers (0 and 1), and the music voices' records.
void fuzzFlow(std::span<std::uint8_t> ram, Rng& rng) {
  const std::uint32_t id = rng.below(8) == 0 ? 0xFFFFFFFFu : 1 + rng.below(0x2C);
  put32(ram, kamata::v1::sound_memory::kStreamId, id);
  put32(ram, kamata::v1::sound_memory::kStreamBufferBase, rng.below(10) == 0 ? 0 : 0x1A0D700);
  put32(ram, kamata::v1::sound_memory::kStreamBufferSize, rng.below(10) == 0 ? rng.below(2) : 0x100);
  put32(ram, kGp - 0x5A84, 0x100000);
  for (std::uint32_t i = 0; i < 23; ++i) put32(ram, kamata::v1::sound_memory::kStreamTrackLevels + 4 * i, pickLevel(rng));
  put32(ram, kGp - 0x62E4, pickLevel(rng));
  put32(ram, kGp - 0x62E0, pickLevel(rng));
  put32(ram, 0x334394, 0);
  put32(ram, 0x334398, 1);
  for (std::uint32_t r = 0; r < 8; ++r) {
    put16(ram, kRamps + r * 10, rng.u32());
    ram[kRamps + r * 10 + 2] = static_cast<std::uint8_t>(rng.below(2));
  }
  for (std::uint32_t v = 46; v <= 47; ++v) {
    const std::uint32_t voice = kVoices + v * kVoiceStride;
    put32(ram, voice + 0x44, rng.below(3) == 0 ? 0xFFFFFFFFu : rng.below(2));
    ram[voice + 0x54] = static_cast<std::uint8_t>(rng.below(3));
    put16(ram, voice + 0x56, rng.below(256));
    ram[voice + 0x65] = static_cast<std::uint8_t>(rng.below(8));
    put16(ram, voice + 0x60, rng.u32());
    put16(ram, voice + 0x62, rng.u32());
    put32(ram, voice + 0x4C, rng.below(8));
    put32(ram, voice + 0x48, 0);
    ram[voice + 0x64] = 0;
  }
  put32(ram, 0x335044, 0);
  for (std::uint32_t g = 0; g < 8; ++g) put16(ram, 0x1D73B70 + g * 0x18 + 0xA, rng.below(4) == 0 ? 0 : rng.below(300));
  put32(ram, kGp - 0x6330, rng.below(3) != 0 ? 1 : 0);
}

// The voices a mode switch works on: every voice's lock, slot word and state word, the stream voices without an owner (the original unlinks one that has: 0x296848, which no sound does to
// a locked voice) and the others without an owner too (the handle words are the tree's).
void fuzzVoices(std::span<std::uint8_t> ram, Rng& rng) {
  for (std::uint32_t v = 0; v < 48; ++v) {
    const std::uint32_t voice = kVoices + v * kVoiceStride;
    ram[voice + 0x66] = static_cast<std::uint8_t>(v >= 45 || rng.below(3) == 0 ? 1 : 0);
    put32(ram, voice + 0x44, rng.below(3) == 0 ? 0xFFFFFFFFu : rng.below(2));
    put32(ram, voice + 0x48, 0);
    put32(ram, voice + 0x4C, 0);  // no voice names a sound group: the loader reads the group of a voice that is in use only, and the stop-all frees them (the records of a group are not the case's)
    put32(ram, voice + 0x40, rng.below(3));
    put32(ram, voice + 0x04, rng.below(3) == 0 ? 0 : rng.u32() & 0x600FF);
    put32(ram, 0x1D72340 + v * 8, rng.below(4));
    put32(ram, 0x1D72340 + v * 8 + 4, rng.below(4));
  }
}

// A small number, mostly, with the edges.
std::uint32_t small(Rng& rng, std::uint32_t limit) {
  switch (rng.below(8)) {
    case 0: return 0;
    case 1: return limit;
    default: return rng.below(limit + 1);
  }
}

std::uint32_t pickToken(Rng& rng) {
  static const std::uint32_t tokens[] = {0x1B44700, 0x1A0D700, 0x2000, 0x0, 0x1000000};
  return tokens[rng.below(5)];
}

void fuzzStreams(std::span<std::uint8_t> ram, Rng& rng, std::uint32_t token) {
  put32(ram, kToken, token);
  put32(ram, kLock, 0);
  put32(ram, kCore, 1);
  put32(ram, kRecordPointer, kamata::v1::sound_memory::kStreamDriverRecord);  // the game keeps the record's uncached alias (0x21D7BE80), which the execution layer does not map; the cached address names the same bytes
  put32(ram, kDiscRead, static_cast<std::uint32_t>(static_cast<std::int32_t>(rng.below(5)) - 2));
  put32(ram, kDiscRead + 4, static_cast<std::uint32_t>(static_cast<std::int32_t>(rng.below(5)) - 2));
  for (std::uint32_t s = 0; s < 3; ++s) {
    const std::uint32_t base = kamata::v1::sound_memory::channelAddress(static_cast<std::int32_t>(s));
    const bool open = rng.below(8) != 0;
    ram[base + 0x00] = open ? 1 : 0;
    ram[base + 0x01] = static_cast<std::uint8_t>(47 - s);
    static const std::uint32_t strides[] = {0x100, 0x200, 0x400, 0x80, 0};
    put32(ram, base + 0x04, rng.below(4) != 0 ? strides[rng.below(5)] : rng.u32() & 0xFFFF);
    const bool silent = rng.below(3) == 0;
    put32(ram, base + 0x0C, silent ? token : (rng.u32() & 0x1FFFF00));
    ram[base + 0x14] = static_cast<std::uint8_t>(rng.below(2));
    const bool memoryClip = rng.below(3) == 0;  // a clip from the game's memory: its buffer, address, blocks loaded and length
    ram[base + 0x15] = memoryClip ? 1 : 0;
    put32(ram, base + 0x10, 0x1A00000 + 0x1000 * rng.below(0x100));
    put32(ram, base + 0x18, 0x100000 + 0x800 * rng.below(0x400));
    put16(ram, base + 0x1C, small(rng, 12));
    put16(ram, base + 0x1E, small(rng, 12));
    ram[base + 0x20] = static_cast<std::uint8_t>(rng.below(2));
    put16(ram, base + 0x22, static_cast<std::uint32_t>(static_cast<std::int32_t>(small(rng, 40)) - 2));
    put16(ram, base + 0x24, static_cast<std::uint32_t>(static_cast<std::int32_t>(small(rng, 40)) - 1));
    ram[base + 0x26] = static_cast<std::uint8_t>(rng.below(2));
    ram[base + 0x27] = static_cast<std::uint8_t>(rng.below(5));
    const bool disc = rng.below(2) == 0;
    ram[base + 0x28] = disc ? 1 : 0;
    put32(ram, base + 0x2C, rng.below(6) == 0 ? 0xFFFFFFFFu : small(rng, 60));
    put32(ram, base + 0x30, rng.below(1000));
    put32(ram, base + 0x34, 1 + small(rng, 64));
    put32(ram, base + 0x38, 1 + rng.below(16));
    put32(ram, base + 0x3C, 0x1A00000 + 0x800 * rng.below(0x400));
    static const std::uint32_t startStrides[] = {0x200, 0x400, 0x100, 0};
    put32(ram, base + 0x40, startStrides[rng.below(4)]);
    put32(ram, base + 0x44, small(rng, 20));
    static const std::uint32_t lengths[] = {2, 4, 8, 16, 32, 6, 1, 0};
    const std::uint32_t phaseLength = rng.below(8) == 0 ? rng.below(40) : lengths[rng.below(8)];
    const std::uint32_t readHalf = rng.below(2);
    ram[base + 0x4D] = static_cast<std::uint8_t>(readHalf);
    put16(ram, base + 0x4A, phaseLength);
    const std::uint32_t atHalf = static_cast<std::uint32_t>((static_cast<std::int32_t>(readHalf) * static_cast<std::int32_t>(phaseLength)) / 2);
    put16(ram, base + 0x48, rng.below(2) == 0 ? atHalf : small(rng, phaseLength + 1));
    ram[base + 0x4E] = static_cast<std::uint8_t>(rng.below(4));
    ram[base + 0x4F] = static_cast<std::uint8_t>(rng.below(4) != 0 ? 1 : 0);
    // the driver's record: the page address the slot was last given, and the word the refill compares it with
    put32(ram, kamata::v1::sound_memory::streamSentAddress(s), rng.below(3) == 0 ? token : (rng.u32() & 0x1FFFF00));
    put32(ram, kamata::v1::sound_memory::kStreamPreviousSent + 4 * s, rng.below(3) == 0 ? token : (rng.u32() & 0x1FFFF00));
    const std::uint32_t voice = kVoices + (47 - s) * kVoiceStride;
    put32(ram, voice + 0x40, rng.below(3));
    put32(ram, voice + 0x04, rng.below(3) == 0 ? 0 : rng.u32() & 0x600FF);
  }
}

// The slot mask the callbacks are given and the voice mask the original takes for it: bit s of the slots is voice 47 - s, bit 23 - s of its core.
std::uint32_t voiceMask(std::uint32_t slots) {
  std::uint32_t mask = 0;
  for (std::uint32_t s = 0; s < 3; ++s)
    if ((slots >> s) & 1u) mask |= 1u << (23 - s);
  return mask;
}

std::string describe(const kamata::sim::SoundEvent& e) {
  if (const auto* c = std::get_if<kamata::sim::StreamClip>(&e)) return "clip " + std::to_string(c->slot) + " " + std::to_string(c->clip) + " " + std::to_string(c->pages);
  if (const auto* s = std::get_if<kamata::sim::StreamStop>(&e)) return "stop " + std::to_string(s->slot);
  if (const auto* m = std::get_if<kamata::sim::StreamMemoryClip>(&e)) return "memory clip " + std::to_string(m->slot) + " " + std::to_string(m->place) + " " + std::to_string(m->blocks);
  return "other";
}

}  // namespace

int main(int argc, char** argv) {
  const char* path = nullptr;
  unsigned iterations = 20000;
  std::uint64_t seed = 0x5354524Dull;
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
  if (get32(baseRam, kRecordPointer) == 0) {
    std::printf("ERROR: the image has no driver record\n");
    return 2;
  }

  machine.registerFunction(0x297288u, &sub_00297288_0x297288);
  machine.registerFunction(0x297908u, &sub_00297908_0x297908);
  machine.registerFunction(0x297858u, &sub_00297858_0x297858);
  machine.registerFunction(0x2971A0u, &sub_002971A0_0x2971a0);
  machine.registerFunction(0x2967B0u, &sub_002967B0_0x2967b0);
  machine.registerFunction(0x297F70u, &sub_00297CC0_0x297cc0);
  machine.registerFunction(0x298668u, &sub_00298390_0x298390);
  machine.registerFunction(0x2981D8u, &sub_002981D8_0x2981d8);
  machine.registerFunction(0x2982B0u, &sub_002981D8_0x2981d8);
  machine.registerFunction(0x2982F8u, &sub_002982F8_0x2982f8);
  machine.registerFunction(0x298348u, &sub_00298348_0x298348);
  machine.registerFunction(0x297C88u, &sub_00297C88_0x297c88);
  machine.registerFunction(0x292FE0u, &sub_00292FE0_0x292fe0);
  machine.registerFunction(0x293000u, &sub_00293000_0x293000);
  machine.registerFunction(0x294D20u, &sub_00294D20_0x294d20);
  machine.registerFunction(0x2A1010u, &sub_002A1010_0x2a1010);
  machine.registerFunction(0x2A1118u, &sub_002A1118_0x2a1118);
  machine.registerFunction(0x2A12F0u, &sub_002A12F0_0x2a12f0);
  machine.registerFunction(0x2A1360u, &sub_002A1360_0x2a1360);
  machine.registerFunction(0x2A13A0u, &sub_002A13A0_0x2a13a0);
  machine.registerFunction(0x2986F0u, &sub_00298390_0x298390);
  machine.registerFunction(0x2971F8u, &sub_002971F8_0x2971f8);
  machine.registerFunction(0x297180u, &sub_00297180_0x297180);
  // the places inside these functions where a call returns to (a function that returns to a place in itself is resumed there by the dispatcher)
  for (const std::uint32_t address : {0x297070u, 0x2970ECu}) machine.registerFunction(address, &sub_00297008_0x297008);
  for (const std::uint32_t address : {0x297220u, 0x297260u}) machine.registerFunction(address, &sub_002971F8_0x2971f8);
  machine.registerFunction(0x297008u, &dmaStandIn);
  machine.registerFunction(0x2DC780u, &dmaStandIn);
  machine.registerFunction(0x296FC0u, &nothing);
  machine.registerFunction(0x298088u, &takeRead);
  machine.registerFunction(0x2C5F40u, &nothing);
  machine.registerFunction(0x294880u, &countCommand);
  for (const std::uint32_t address : {0x296848u, 0x2A2910u}) machine.registerFunction(address, &unexpected);
  machine.registerFunction(0x294000u, &flushStandIn);
  machine.registerFunction(0x2C5AC0u, &driverCall);
  machine.registerFunction(0x298EB0u, &nothing);
  machine.registerFunction(0x297C38u, &sub_00297C38_0x297c38);
  machine.registerFunction(0x297C70u, &sub_00297C70_0x297c70);
  machine.registerFunction(0x298B40u, &sub_00298B40_0x298b40);
  machine.registerFunction(0x298C38u, &sub_00298C38_0x298c38);
  machine.registerFunction(0x298E40u, &sub_00298E40_0x298e40);
  machine.registerFunction(0x298F28u, &sub_00298F28_0x298f28);
  machine.registerFunction(0x2A0E48u, &sub_002A0E48_0x2a0e48);
  machine.registerFunction(0x2965D8u, &sub_002965D8_0x2965d8);
  machine.registerFunction(0x29A3F0u, &sub_0029A3F0_0x29a3f0);
  machine.registerFunction(0x294C78u, &sub_00294C78_0x294c78);
  machine.registerFunction(0x297CC0u, &sub_00297CC0_0x297cc0);
  machine.registerFunction(0x212118u, &sub_00212118_0x212118);
  for (const std::uint32_t address : {0x299438u, 0x299418u, 0x2042F0u, 0x214738u, 0x2A0A50u}) machine.registerFunction(address, &nothing);

  kamata::sim::SoundData soundData;
  soundData.enabled = true;
  for (std::uint32_t i = 0; i < 41; ++i) soundData.streams.push_back({static_cast<std::int32_t>(get32(baseRam, 0x30C258 + 16 * i)), static_cast<std::int32_t>(get32(baseRam, 0x30C258 + 16 * i + 4))});
  const auto panOf = [&](std::uint32_t i) -> std::uint16_t {
    std::uint16_t value = 0;
    std::memcpy(&value, baseRam.data() + kPanTable + 2 * i, 2);
    return value;
  };
  Rng rng(seed);
  unsigned compared = 0, stateDiffers = 0, readsDiffer = 0, refusedPort = 0, printed = 0, printedRefusals = 0, readsMade = 0, stops = 0, clips = 0, memoryClips = 0, commandsAsked = 0, commandsWrong = 0;
  unsigned byFunction[19] = {}, flowCalls = 0, flowDiffers = 0, modeCompared = 0, voicesKeyedOff = 0, maskDiffers = 0;
  std::vector<std::string> loaderErrors;
  std::map<std::string, unsigned> fieldsDiffering;
  for (unsigned n = 0; n < iterations; ++n) {
    std::memcpy(machine.mutableRam().data(), baseRam.data(), baseRam.size());
    std::memcpy(machine.mutableScratchpad().data(), baseScratch.data(), baseScratch.size());
    const std::uint32_t token = pickToken(rng);
    fuzzStreams(machine.mutableRam(), rng, token);
    fuzzFlow(machine.mutableRam(), rng);
    loaderErrors.clear();
    auto portState = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
    portState->sound.globals.channelToken = token;

    // What is called: one of the five functions, with arguments that name the slots as the game does.
    const unsigned which = rng.below(19);
    const std::uint32_t streamId = 1 + rng.below(0x2A), flag = rng.below(2), pairNumber = rng.below(4);
    const std::uint32_t slots = 1 + rng.below(7);
    const std::uint32_t slot = rng.below(3);
    const std::uint32_t address = 0x1A00000 + 0x100 * rng.below(0x1000), pages = small(rng, 300), stride = 0x100;
    g_reads.clear();
    g_commands = 0;
    g_driverCalls = g_flushes = 0;
    g_keyMasks.clear();
    if (which >= 11) {  // the mode switches: voices and slots as a switch finds them; the set-up needs every slot idle (open: none, or closed state: the stop's wait is the driver's)
      fuzzVoices(machine.mutableRam(), rng);
      for (std::uint32_t s = 0; s < 3; ++s) {
        const std::uint32_t base = kamata::v1::sound_memory::channelAddress(static_cast<std::int32_t>(s));
        machine.mutableRam()[base + 0x00] = static_cast<std::uint8_t>(rng.below(2));
        if (which == 14 && machine.mutableRam()[base + 0x00] != 0) machine.mutableRam()[base + 0x27] = 4;
      }
      portState = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
      portState->sound.globals.channelToken = token;
    }
    std::int32_t original = 0, ported = 0;
    kamata::sim::SilencedVoices silenced{};
    std::vector<kamata::sim::SoundEvent> events;
    std::vector<kamata::sim::ReadRequest> portReads;
    const auto sink = [&](const kamata::sim::SoundEvent& e) { events.push_back(e); };
    const auto hook = [&](const kamata::sim::ReadRequest& r) { portReads.push_back(r); };
    bool refused = false;
    try {
      auto& streams = portState->sound.streams;
      switch (which) {
        case 0:
          machine.callFunction(0x297288u, {voiceMask(slots)});
          kamata::sim::refillStreams(streams, static_cast<std::uint8_t>(slots), token, sink, hook);
          break;
        case 1:
          machine.callFunction(0x297908u, {voiceMask(slots), 4});
          kamata::sim::prepareStreams(streams, static_cast<std::uint8_t>(slots), token, sink, hook);
          break;
        case 2:
          machine.callFunction(0x297858u, {voiceMask(slots)});
          kamata::sim::finishStreams(streams, static_cast<std::uint8_t>(slots), [&](std::int32_t voice) {
            kamata::sim::SoundVoice& v = portState->sound.voices[static_cast<std::size_t>(voice)];
            v.key = 2;
            v.updateBits = 0;
          });
          break;
        case 3:
          machine.callFunction(0x297F70u, {slot, address, pages, 0, stride});
          kamata::sim::restartClip(streams, slot, address, pages, sink);
          break;
        case 4:
          machine.callFunction(0x298668u, {slot});
          kamata::sim::silenceSlot(streams, slot, token, sink);
          break;
        case 5: {
          machine.callFunction(0x2A1118u, {streamId, flag});
          kamata::sim::StateSoundTables tables(portState->sound, soundData);
          tables.globals().channelToken = token;
          kamata::sim::startMusicStream(tables, soundData.streams, static_cast<std::int32_t>(streamId), flag != 0, panOf, sink);
          if (!events.empty()) {  // the one read the start asks for
            const kamata::sim::StreamSlot& left = streams.slots[0];
            portReads.push_back({left.readHalf, left.readStart, left.bufferPages, left.readHalf * left.bufferPages});
          }
          break;
        }
        case 6: {
          machine.callFunction(0x2A13A0u, {});
          kamata::sim::StateSoundTables tables(portState->sound, soundData);
          kamata::sim::stopMusicStream(tables, sink);
          break;
        }
        case 7: {
          machine.callFunction(0x2A1360u, {});
          kamata::sim::StateSoundTables tables(portState->sound, soundData);
          kamata::sim::runMusicStream(tables, sink);
          break;
        }
        case 8: {
          machine.callFunction(0x2A12F0u, {pairNumber});
          kamata::sim::StateSoundTables tables(portState->sound, soundData);
          kamata::sim::chooseMusicPair(tables, static_cast<std::int32_t>(pairNumber), sink);
          break;
        }
        case 9: {  // the second channel function: a clip from the game's memory (the tree always passes the repeat flag 0 and the stride 0x100)
          const std::uint32_t clipAddress = rng.below(4) == 0 ? 0 : 0x100000 + 0x800 * rng.below(0x400), blocks = small(rng, 40);
          machine.callFunction(0x2986F0u, {slot, clipAddress, blocks, 0, stride});
          kamata::sim::restartMemoryClip(streams, slot, clipAddress, blocks, sink);
          break;
        }
        case 11: {  // 0x298E40: every slot closed
          machine.callFunction(0x298E40u, {});
          kamata::sim::StateSoundTables tables(portState->sound, soundData);
          kamata::sim::closeStreams(tables);
          break;
        }
        case 12: {  // 0x297CC0: the first free record opened
          const std::uint32_t left = rng.below(3) == 0 ? 0x3FFF : rng.u32() & 0xFFFF, right = rng.u32() & 0xFFFF, ramp = rng.below(8);
          machine.callFunction(0x297CC0u, {left, right, ramp});
          original = machine.resultWord();
          kamata::sim::StateSoundTables tables(portState->sound, soundData);
          ported = kamata::sim::openStreamSlot(tables, static_cast<std::int32_t>(left), static_cast<std::int32_t>(right), static_cast<std::int32_t>(ramp));
          modeCompared += original == ported ? 1 : 0;
          if (original != ported) ++maskDiffers;
          break;
        }
        case 13: {  // 0x298B40: the slots of a mask woken
          const std::uint32_t mask = rng.below(8);
          machine.callFunction(0x298B40u, {mask});
          kamata::sim::StateSoundTables tables(portState->sound, soundData);
          kamata::sim::wakeStreamSlots(tables, mask);
          break;
        }
        case 14: {  // 0x2A0E48: the whole set-up, from idle slots
          machine.callFunction(0x2A0E48u, {0xFFFFFFFFu});
          original = machine.resultWord();
          kamata::sim::StateSoundTables tables(portState->sound, soundData);
          ported = kamata::sim::reopenStreams(tables) ? 1 : 0;
          if (original != ported) ++maskDiffers;
          break;
        }
        case 15: {  // 0x2965D8 after its flush: the voices not locked are freed and keyed off
          machine.callFunction(0x2965D8u, {});
          kamata::sim::StateSoundTables tables(portState->sound, soundData);
          silenced = kamata::sim::silenceUnlockedVoices(tables);
          if (g_keyMasks.size() != 2 || g_keyMasks[0] != silenced.keyOffMasks[0] || g_keyMasks[1] != silenced.keyOffMasks[1]) ++maskDiffers;
          voicesKeyedOff += static_cast<unsigned>(std::popcount(silenced.keyOffMasks[0]) + std::popcount(silenced.keyOffMasks[1]));
          break;
        }
        case 16: {  // the mode machine 0x212118: its calls into the music against race_music_stage.h's, over the words it reads
          auto ram = machine.mutableRam();
          const std::uint32_t mode = rng.below(3);  // the modes whose music calls are ported: the flyover, the countdown and the start
          static const std::uint32_t frames[] = {0, 1, 0xB4, 0xB5, 0xB6, 0x1A3, 0x1A4, 0x1A5, 0x300};
          static const std::int32_t tracks[] = {-1, 0, 1, 5, -2};
          kamata::sim::Race race{};
          race.padsHeld = rng.below(6) == 0 ? 1 : 0;
          race.modeSeen = static_cast<std::int32_t>(mode);
          race.gameMode = static_cast<std::int32_t>(rng.below(6) == 0 ? (mode + 1) % 3 : mode);
          race.frameCounter = static_cast<std::int32_t>(rng.below(4) == 0 ? rng.below(0x400) : frames[rng.below(9)]);
          race.carCount = static_cast<std::int32_t>(rng.below(16));
          race.trackChoice = tracks[rng.below(5)];
          put32(ram, 0x1DC0150, race.padsHeld);
          put32(ram, 0x1DC0144, static_cast<std::uint32_t>(race.modeSeen));
          put32(ram, 0x1DC0140, static_cast<std::uint32_t>(race.gameMode));
          put32(ram, 0x1DC0138, static_cast<std::uint32_t>(race.frameCounter));
          put32(ram, 0x1DBFD14, static_cast<std::uint32_t>(race.carCount));
          put32(ram, 0x1DC0B74, static_cast<std::uint32_t>(race.trackChoice));
          g_musicCalls.clear();
          machine.registerFunction(0x2A1360u, &recordGo);
          machine.registerFunction(0x2A13A0u, &recordStop);
          machine.registerFunction(0x2A1118u, &recordStart);
          machine.registerFunction(0x299438u, &recordRaise);
          machine.callFunction(0x212118u, {});
          machine.registerFunction(0x299438u, &nothing);
          machine.registerFunction(0x2A1360u, &sub_002A1360_0x2a1360);
          machine.registerFunction(0x2A13A0u, &sub_002A13A0_0x2a13a0);
          machine.registerFunction(0x2A1118u, &sub_002A1118_0x2a1118);
          const kamata::sim::RaceMusicCalls calls = kamata::sim::raceMusicCalls(race, kamata::sim::RaceEnd{});
          std::vector<std::string> expected;
          if (calls.raiseRamps)
            for (const std::int32_t ramp : kamata::sim::kCountdownRamps) expected.push_back("raise " + std::to_string(ramp) + " " + std::to_string(kamata::sim::kCountdownRampFrames));
          if (calls.go) expected.push_back("go");
          if (calls.swapToTrack) {
            expected.push_back("stop");
            if (race.trackChoice >= 0) expected.push_back("start " + std::to_string(kamata::sim::kRaceTrackFirstId + race.trackChoice) + " 1");
          }
          ++flowCalls;
          if (expected != g_musicCalls) {
            if (flowDiffers++ < 3) std::printf("iteration %u: the mode machine (mode %u, frame %d, held %u, cars %d, track %d) asked for %zu music calls, the port %zu\n", n, mode, race.frameCounter, race.padsHeld, race.carCount, race.trackChoice, g_musicCalls.size(), expected.size());
          }
          break;
        }
        case 17: case 18: {  // 0x299438: a ramp raised to the level its setting names (0x299388, the 16-step table of each ramp and the selector bytes), ramp 2 clearing the flag word; 0x29A3F0: every current set to its level
          static const std::int32_t frames[] = {-1, 0, 1, 0xF, 0x32, 0x1A4};
          const std::uint32_t ramp = rng.below(5);
          const std::int32_t count = frames[rng.below(6)];
          auto ram = machine.mutableRam();
          for (std::uint32_t r = 0; r < kamata::sim::kLevelRamps; ++r) {
            for (std::uint32_t step = 0; step < kamata::sim::kLevelSteps; ++step) {
              put32(ram, 0x1E37468 + 0x40 * r + 4 * step, rng.u32());
              std::uint16_t level = 0;
              std::memcpy(&level, ram.data() + 0x1E37468 + 0x40 * r + 4 * step, 2);
              soundData.rampLevels.table[r][step] = level;
            }
            ram[0x334380 + r] = static_cast<std::uint8_t>(rng.below(kamata::sim::kLevelSteps));
            soundData.rampLevels.selector[r] = ram[0x334380 + r];
          }
          put32(ram, 0x3343A0, rng.u32());
          portState = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
          portState->sound.globals.channelToken = token;
          kamata::sim::StateSoundTables tables(portState->sound, soundData);
          if (which == 17) {
            machine.registerFunction(0x299438u, &sub_00299438_0x299438);
            machine.callFunction(0x299438u, {ramp, static_cast<std::uint32_t>(count)});
            machine.registerFunction(0x299438u, &nothing);
            kamata::sim::raiseSoundRamp(tables, soundData.rampLevels, static_cast<std::int32_t>(ramp), count);
          } else {
            machine.callFunction(0x29A3F0u, {});
            kamata::sim::resetSoundRamps(tables, soundData.rampLevels);
          }
          break;
        }
        default:  // the flush's seam: the next block of each memory clip whose pages crossed a half
          machine.callFunction(0x2971F8u, {});
          kamata::sim::runMemoryClipSeam(streams);
          break;
      }
    } catch (const kamata::sim::SimFault& fault) {
      refused = true;
      if (printedRefusals++ < 3) std::printf("iteration %u (seed %llu): the port refused: %s\n", n, static_cast<unsigned long long>(seed), fault.what());
    }
    ++compared;
    if (refused) {
      ++refusedPort;
      continue;
    }
    ++byFunction[which];
    if (which == 16) continue;  // the machine counts its own words: only its music calls are compared
    auto generatedState = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);

    // The functions that name a closed slot do nothing in the original (0x297F70, 0x298668): the port makes no event then either.
    std::vector<std::string> portEvents;
    for (const auto& e : events) portEvents.push_back(describe(e));
    clips += static_cast<unsigned>(std::count_if(events.begin(), events.end(), [](const auto& e) { return std::holds_alternative<kamata::sim::StreamClip>(e); }));
    memoryClips += static_cast<unsigned>(std::count_if(events.begin(), events.end(), [](const auto& e) { return std::holds_alternative<kamata::sim::StreamMemoryClip>(e); }));
    stops += static_cast<unsigned>(std::count_if(events.begin(), events.end(), [](const auto& e) { return std::holds_alternative<kamata::sim::StreamStop>(e); }));
    // The reads: the generated function's, in order, as the port's hook was given them (the destination is the half's offset in pages).
    bool readsSame = g_reads.size() == portReads.size();
    for (std::size_t i = 0; readsSame && i < g_reads.size(); ++i) {
      const DiscRead& g = g_reads[i];
      const kamata::sim::ReadRequest& p = portReads[i];
      readsSame = g.sector == static_cast<std::uint32_t>(p.sector) && g.pages == static_cast<std::uint32_t>(p.pages) && g.half == static_cast<std::uint32_t>(p.half);
    }
    readsMade += static_cast<unsigned>(g_reads.size());
    commandsAsked += g_commands;
    const bool asksOnce = which == 1 || which == 13 || (which == 14 && original == 1);  // the prepared callback asks the driver for the start; the wake-up for the preparing
    if (g_commands != (asksOnce ? 1u : 0u) || (which != 15 && which != 14 && which != 12 && which != 13 && which != 11 && g_driverCalls != 0) || (which < 11 && g_flushes != 0)) ++commandsWrong;
    auto differences = kamata::v1::compareWholeStates(*portState, *generatedState);
    // The loader reads the sound group of a voice that is in use only: the stop-all frees them, so the state loaded after the original lacks the records the port's (loaded before) still has.
    if (which == 15) std::erase_if(differences, [](const auto& d) { return d.where.rfind("sound group ", 0) == 0; });
    for (const auto& d : differences) ++fieldsDiffering[d.where];
    if (!readsSame) ++readsDiffer;
    if (!differences.empty()) ++stateDiffers;
    if ((!readsSame || !differences.empty()) && printed++ < 3) {
      std::printf("iteration %u (seed %llu, function %u, slots %u): reads %s (%zu against %zu); state: %zu fields differ\n", n, static_cast<unsigned long long>(seed), which, slots, readsSame ? "equal" : "DIFFER", g_reads.size(),
                  portReads.size(), differences.size());
      for (std::size_t i = 0; i < differences.size() && i < 6; ++i) std::printf("    %s\n", differences[i].where.c_str());
      for (std::size_t i = 0; i < 3; ++i) {
        const kamata::sim::StreamSlot& p = portState->sound.streams.slots[i];
        const kamata::sim::StreamSlot& g = generatedState->sound.streams.slots[i];
        std::printf("    slot %zu: open %u/%u disc %u/%u pos %d/%d len %d/%d base %x/%x state %u/%u; memory clip %u/%u changed %u/%u half %u/%u blocks %d/%d of %d/%d repeat %u/%u\n", i, p.open, g.open, p.disc, g.disc,
                    p.position, g.position, p.length, g.length, p.base, g.base, p.state, g.state, p.memoryClip, g.memoryClip, p.changed, g.changed, p.half, g.half, p.blocksLoaded, g.blocksLoaded, p.blocks, g.blocks, p.repeat, g.repeat);
      }
      for (std::size_t i = 0; i < 3; ++i)
        std::printf("    slot %zu: sent port %x generated %x, previous port %x generated %x\n", i, portState->sound.streams.sent[i], generatedState->sound.streams.sent[i], portState->sound.streams.previousSent[i],
                    generatedState->sound.streams.previousSent[i]);
    }
  }
  std::printf("%u runs compared (callbacks %u, channel calls %u (%u of a clip from the game's memory), the flush's seam %u, music starts %u, other flow calls %u; %u the port refused): %u with different reads, %u with a different state; %u disc reads, %u clip events (%u from the game's memory), %u stop events, %u commands "
              "asked, %u calls outside the set, %u violations\n",
              compared, byFunction[0] + byFunction[1] + byFunction[2], byFunction[3] + byFunction[4] + byFunction[9], byFunction[9], byFunction[10], byFunction[5], byFunction[6] + byFunction[7] + byFunction[8], refusedPort, readsDiffer, stateDiffers, readsMade, clips, memoryClips, stops, commandsAsked, commandsWrong, g_unexpected, machine.violations().count);
  std::printf("mode switches: %u closings, %u slot openings (%u compared by the slot returned), %u wake-ups, %u whole set-ups, %u stop-alls (%u voices keyed off), %u ramp raises, %u ramp resets; %u results or key-off masks that differ; %u mode-machine ticks, %u with different music calls\n", byFunction[11], byFunction[12], modeCompared,
              byFunction[13], byFunction[14], byFunction[15], voicesKeyedOff, byFunction[17], byFunction[18], maskDiffers, flowCalls, flowDiffers);
  for (const auto& [where, count] : fieldsDiffering) std::printf("  state field %s: %u\n", where.c_str(), count);
  return (readsDiffer != 0 || stateDiffers != 0 || maskDiffers != 0 || flowDiffers != 0 || g_unexpected != 0 || machine.violations().count != 0 || compared == 0 || readsMade == 0) ? 1 : 0;
}
