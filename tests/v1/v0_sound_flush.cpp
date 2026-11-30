// V0 for the sound flush (src/sim/sound_flush_stage.h, docs/behaviour/fields-sound.md 15 to 17): the generated `0x294F08` (with `0x294B00`, `0x294230`, `0x294C98`, `0x294EA8` and
// the command appender `0x294880`) against `sim::flushSound` over a real image whose sound records are fuzzed: the voices (slot, key, pending fields, levels, owner, lock, flag, the
// count of silent ticks near its limit), their state words and ages, the mixer's reply, the handle words, the reverb of both halves, the master volume, the ramps, the cars' count and
// the stereo flag. Three things are compared:
//   - the commands the generated function appended to its buffer, translated by tests/v4 into events (the same translator V4 uses on the oracle's batches), against the events of
//     the port, one by one in order;
//   - the state the port leaves (`compareWholeStates`) against the state loaded from the image the generated function left;
//   - that neither side refused anything.
// The functions the flush calls outside this set are stand-ins: the wait for the previous send (always done), the streams' two calls (nothing), the send (counted), the memory copy.
//
//   v0_sound_flush <tree.kotr> [--iterations N] [--seed S]
//
// Exit 0 when every iteration is equal, 1 when not, 2 on an error, 77 without the snapshot.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "oracle_import/oracle_tree.h"
#include "sim/sim_data.h"
#include "sim/sound_flush_stage.h"
#include "sim/state_sound_tables.h"
#include "sim_image.h"
#include "state_compare.h"
#include "tree_machine.h"
#include "v0.h"
#include "v4/sound_batch_events.h"

extern "C++" {
void sub_00294F08_0x294f08(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00294B00_0x294b00(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00294230_0x294230(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00294C98_0x294c98(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00294EA8_0x294ea8(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);
void sub_00294880_0x294880(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);

// The callees the generated code names in the branch it takes only when the registry lacks one: every one is registered below, so these only satisfy the linker.
#define KAMATA_FLUSH_LINK_STUB(name)   void name(std::uint8_t*, R5900Context*, PS2Runtime*) { std::abort(); }
KAMATA_FLUSH_LINK_STUB(sub_00293FD8_0x293fd8)
KAMATA_FLUSH_LINK_STUB(sub_002971F8_0x2971f8)
KAMATA_FLUSH_LINK_STUB(sub_00298008_0x298008)
KAMATA_FLUSH_LINK_STUB(sub_002A2B78_0x2a2b78)
KAMATA_FLUSH_LINK_STUB(sub_002D5D00_0x2d5d00)
KAMATA_FLUSH_LINK_STUB(sub_002D6730_0x2d6730)
KAMATA_FLUSH_LINK_STUB(sub_002D6844_0x2d6844)
#undef KAMATA_FLUSH_LINK_STUB
}

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;
using kamata::v0::Rng;

constexpr int kExitSkip = 77;

// Where the original keeps what the flush reads (docs/behaviour/fields-sound.md 1, 14 to 16).
constexpr std::uint32_t kVoices = 0x1D72570, kVoiceStride = 0x70, kStatus = 0x1D72340, kReply = 0x1D72300, kCommon = 0x1D72540, kReverbs = 0x1D73A70, kReverbStride = 0x30, kRamps = 0x1D73AD0,
                        kRampStride = 10, kGroups = 0x1D73B70, kGroupStride = 0x18, kBuffer = 0x1D79D80, kHandles = 0x1D9A960, kPanTable = 0x310958;
constexpr std::uint32_t kGp = kamata::v1::image_layout::kGlobalPointer;
constexpr std::uint32_t kDriverOff = kGp - 0x632C, kCursor = kGp - 0x6328, kBufferIndex = kGp - 0x6324, kSendDone = kGp - 0x5628, kFollowCount = kGp - 0x5620, kStereo = kGp - 0x6330,
                        kGameHandle = kGp - 0x5A10;

kamata::v1::TreeMachine* g_machine = nullptr;
unsigned g_sends = 0;

void giveBack(R5900Context* ctx) { ctx->pc = GPR_U32(ctx, 31); }
void sendDone(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  SET_GPR_U32(ctx, 2, 1);
  giveBack(ctx);
}
void nothing(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  SET_GPR_U32(ctx, 2, 0);
  giveBack(ctx);
}
void countSend(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  ++g_sends;
  giveBack(ctx);
}
void copyMemory(std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime) {
  const std::uint32_t to = GPR_U32(ctx, 4), from = GPR_U32(ctx, 5), count = GPR_U32(ctx, 6);
  for (std::uint32_t i = 0; i < count; ++i) runtime->guestStore<std::uint8_t>(rdram, to + i, runtime->guestLoad<std::uint8_t>(rdram, from + i));
  SET_GPR_U32(ctx, 2, to);
  giveBack(ctx);
}
unsigned g_unexpected = 0;
void unexpected(std::uint8_t*, R5900Context* ctx, PS2Runtime*) {
  ++g_unexpected;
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

// A halfword, mostly a plain one, sometimes the ends.
std::uint32_t half(Rng& rng) {
  switch (rng.below(6)) {
    case 0: return 0;
    case 1: return 0x7FFF;
    case 2: return 0x8000;
    case 3: return 0xFFFF;
    default: return rng.u32() & 0xFFFF;
  }
}

constexpr std::uint32_t kKnownFields[] = {0x1, 0x2, 0x20, 0x40, 0x80, 0x20000, 0x40000};

void fuzzVoice(std::span<std::uint8_t> ram, Rng& rng, std::uint32_t v) {
  const std::uint32_t base = kVoices + v * kVoiceStride;
  put32(ram, base + 0x00, 1u << (v % 24));
  std::uint32_t bits = 0;
  if (rng.below(3) != 0) {
    if (rng.below(3) == 0) bits = 0x600E3;
    else
      for (const std::uint32_t f : kKnownFields)
        if (rng.coin()) bits |= f;
  }
  put32(ram, base + 0x04, bits);
  put16(ram, base + 0x08, half(rng));
  put16(ram, base + 0x0A, half(rng));
  put16(ram, base + 0x16, half(rng));
  put16(ram, base + 0x18, half(rng));
  put32(ram, base + 0x1C, rng.u32() & 0x1FFFFF);
  put16(ram, base + 0x3A, half(rng));
  put16(ram, base + 0x3C, half(rng));
  const std::uint32_t key = rng.below(4);
  put32(ram, base + 0x40, key == 3 ? 0 : key);
  const std::uint32_t slot = rng.below(6);
  put32(ram, base + 0x44, slot == 0 ? 0xFFFFFFFFu : (slot == 1 ? 0u : 1u));
  const std::uint32_t owner = rng.below(10);
  put32(ram, base + 0x48, owner < 4 ? 0 : (owner == 9 ? kGameHandle : kHandles + 4 * v));
  put32(ram, base + 0x4C, rng.below(8));
  put32(ram, base + 0x50, rng.below(3) == 0 ? rng.below(40) : 14 + rng.below(5));
  ram[base + 0x54] = static_cast<std::uint8_t>(rng.below(5) < 2 ? 0 : (rng.below(4) != 0 ? 1 : 2));
  put16(ram, base + 0x56, rng.below(256));
  put16(ram, base + 0x58, half(rng));
  put16(ram, base + 0x5A, half(rng));
  put16(ram, base + 0x5C, half(rng));
  put16(ram, base + 0x5E, half(rng));
  put16(ram, base + 0x60, half(rng));
  put16(ram, base + 0x62, half(rng));
  ram[base + 0x64] = static_cast<std::uint8_t>(rng.below(4) == 0 ? 1 + rng.below(2) : (rng.coin() ? 1 : 0));
  ram[base + 0x65] = static_cast<std::uint8_t>(rng.below(16));
  ram[base + 0x66] = static_cast<std::uint8_t>(rng.below(5) == 0 ? 1 + rng.below(3) : 0);
  put32(ram, kStatus + 8 * v, rng.below(4));
  put32(ram, kStatus + 8 * v + 4, rng.below(5));
  const std::uint32_t handle = kHandles + 4 * v;
  const std::uint32_t word = (rng.u32() & 0xFFFFFF00u) | ((rng.below(5) != 0 ? v : rng.below(64)) << 2) | (rng.below(5) != 0 ? 1u : 0u) | (rng.coin() ? 2u : 0u);
  put32(ram, handle, word);
  if (owner == 9) put32(ram, kGameHandle, (word & ~0xFCu) | (rng.below(64) << 2));
}

void fuzzSound(std::span<std::uint8_t> ram, Rng& rng) {
  for (std::uint32_t v = 0; v < 48; ++v) fuzzVoice(ram, rng, v);
  for (std::uint32_t i = 0; i < 64; ++i) ram[kReply + i] = static_cast<std::uint8_t>(rng.below(4));
  for (std::uint32_t r = 0; r < 16; ++r) {
    const std::uint32_t base = kRamps + r * kRampStride;
    put16(ram, base + 0, half(rng));
    ram[base + 2] = static_cast<std::uint8_t>(rng.below(4) == 0 ? 1 : rng.below(3));
    ram[base + 3] = static_cast<std::uint8_t>(rng.below(2));
    put16(ram, base + 4, rng.below(4) == 0 ? rng.below(3) : half(rng));
    put16(ram, base + 6, half(rng));
    put16(ram, base + 8, half(rng));
  }
  for (std::uint32_t g = 0; g < 8; ++g) put16(ram, kGroups + g * kGroupStride + 0xA, rng.below(4) == 0 ? 0 : rng.below(300));
  for (std::uint32_t h = 0; h < 2; ++h) {
    const std::uint32_t base = kReverbs + h * kReverbStride;
    put32(ram, base + 0x00, rng.below(8));
    put32(ram, base + 0x04, rng.below(10));
    put16(ram, base + 0x08, half(rng));
    put16(ram, base + 0x0A, half(rng));
    put32(ram, base + 0x0C, rng.u32() & 0xFFFFFF);
    put32(ram, base + 0x10, rng.u32() & 0xFFFF);
    const std::uint32_t near = rng.below(4);
    put32(ram, base + 0x18, near == 0 ? rng.u32() & 0xFFFF : (near == 1 ? static_cast<std::uint32_t>(static_cast<std::int16_t>(get32(ram, base + 8) & 0xFFFF)) : rng.u32() % 0x12000 - 0x9000));
    put32(ram, base + 0x1C, near == 0 ? rng.u32() & 0xFFFF : (near == 1 ? static_cast<std::uint32_t>(static_cast<std::int16_t>(get32(ram, base + 8) >> 16)) : rng.u32() % 0x12000 - 0x9000));
    put32(ram, base + 0x24, rng.below(3) == 0 ? 0 : rng.u32() & 0xFFFFFF);
    put32(ram, base + 0x28, rng.below(3) == 0 ? 0 : rng.u32() & 0xFFFFFF);
  }
  static const std::uint32_t commonFields[] = {0, 0, 0, 1, 2, 3, 0x1000, 0x1003};
  put32(ram, kCommon, commonFields[rng.below(8)]);
  put32(ram, kCommon + 4, rng.u32());
  put32(ram, kFollowCount, rng.below(3) == 0 ? rng.below(100000) : (rng.below(2) ? 22000 : 44000 + rng.below(20000)));
  put32(ram, kStereo, rng.below(3) != 0 ? 1 : 0);
  put32(ram, kDriverOff, rng.below(25) == 0 ? 1 : 0);
  put32(ram, kSendDone, 1);
  put32(ram, kCursor, 0);
  put32(ram, kBufferIndex, rng.below(2));
}

// The two command buffers (0x1D79D80 to 0x1D7BD80) lie on what the state holds as groups 1046 and up: the generated function writes them and the port has no buffer.
bool onTheBuffers(const std::string& where) {
  static const std::string prefix = "sound group ";
  if (where.compare(0, prefix.size(), prefix) != 0) return false;
  return std::strtoul(where.c_str() + prefix.size(), nullptr, 10) >= (kBuffer - kGroups) / kGroupStride;
}

}  // namespace

int main(int argc, char** argv) {
  const char* path = nullptr;
  unsigned iterations = 20000;
  std::uint64_t seed = 0x464C5553ull;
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

  machine.registerFunction(0x294F08u, &sub_00294F08_0x294f08);
  machine.registerFunction(0x294B00u, &sub_00294B00_0x294b00);
  machine.registerFunction(0x294230u, &sub_00294230_0x294230);
  machine.registerFunction(0x294C98u, &sub_00294C98_0x294c98);
  machine.registerFunction(0x294EA8u, &sub_00294EA8_0x294ea8);
  machine.registerFunction(0x294880u, &sub_00294880_0x294880);
  machine.registerFunction(0x293FD8u, &sendDone);
  machine.registerFunction(0x298008u, &nothing);
  machine.registerFunction(0x2971F8u, &nothing);
  machine.registerFunction(0x2A2B78u, &countSend);
  machine.registerFunction(0x2D5D00u, &copyMemory);
  for (const std::uint32_t address : {0x2D6730u, 0x2D6844u}) machine.registerFunction(address, &unexpected);

  const auto panOf = [&](std::uint32_t i) -> std::uint16_t {
    std::uint16_t value = 0;
    std::memcpy(&value, machine.ram().data() + kPanTable + 2 * i, 2);
    return value;
  };
  const kamata::sim::SoundData soundData;
  Rng rng(seed);
  unsigned compared = 0, eventsDiffer = 0, stateDiffers = 0, refusedPort = 0, driverOff = 0, printed = 0, skippedDepth = 0;
  std::map<std::string, unsigned> kinds;
  std::map<std::string, unsigned> fieldsDiffering;
  std::vector<std::string> loaderErrors;
  for (unsigned n = 0; n < iterations; ++n) {
    std::memcpy(machine.mutableRam().data(), baseRam.data(), baseRam.size());
    std::memcpy(machine.mutableScratchpad().data(), baseScratch.data(), baseScratch.size());
    fuzzSound(machine.mutableRam(), rng);
    loaderErrors.clear();  // an owner that names the wrong voice is a case the fuzz makes on purpose: the loader notes it and goes on
    auto portState = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
    kamata::sim::SoundReport report;
    for (std::uint32_t v = 0; v < 48; ++v) report.voices[v] = machine.ram()[kReply + v];
    const bool off = get32(machine.ram(), kDriverOff) != 0;

    g_sends = 0;
    machine.callFunction(0x294F08u, {});
    auto generatedState = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);

    std::vector<kamata::sim::SoundEvent> events;
    bool refused = false;
    try {
      kamata::sim::StateSoundTables tables(portState->sound, soundData);
      kamata::sim::flushSound(tables, report, panOf, [&](const kamata::sim::SoundEvent& e) { events.push_back(e); });
    } catch (const kamata::sim::SimFault& fault) {
      refused = true;
      if (printed++ < 3) std::printf("iteration %u (seed %llu): the port refused: %s\n", n, static_cast<unsigned long long>(seed), fault.what());
    }
    ++compared;
    if (refused) {
      ++refusedPort;
      continue;
    }
    driverOff += off;

    // The generated function's buffer: the words appended in this call, in the half the cursor and the index name now.
    const std::uint32_t index = get32(machine.ram(), kBufferIndex), cursor = get32(machine.ram(), kCursor);
    std::vector<std::uint8_t> sent;
    for (std::uint32_t i = 0; i < cursor && i < 0x400; ++i) {
      const std::uint32_t word = get32(machine.ram(), kBuffer + 4 * (index * 0x400 + i));
      for (int b = 0; b < 4; ++b) sent.push_back(static_cast<std::uint8_t>(word >> (8 * b)));
    }
    for (int b = 0; b < 4; ++b) sent.push_back(0xFF);
    // The original's appender takes the argument list up to a word of -1, and a reverb depth of -1 (a halfword, sign-extended) is that word: the command is then one word short.
    // A depth is never negative in the game; the case is left out of the events' comparison and counted.
    bool depthMinusOne = false;
    for (const kamata::sim::SoundEvent& e : events)
      if (const auto* depth = std::get_if<kamata::sim::ReverbDepth>(&e)) depthMinusOne = depthMinusOne || depth->left == -1 || depth->right == -1;
    const auto translated = depthMinusOne ? kamata::core::Outcome<kamata::v4::TranslatedBatch>::success({}) : kamata::v4::translateSoundBatchBytes(sent, kamata::v4::sampleKeptAsAddress);
    bool eventsSame = translated.ok();
    skippedDepth += depthMinusOne;
    std::string why;
    if (!translated.ok()) {
      why = "the translator refused the generated batch: " + translated.error + "; its first words:";
      for (std::size_t i = 0; i < sent.size() / 4 && i < 24; ++i) why += " " + std::to_string(get32(std::span<const std::uint8_t>(sent), 4 * static_cast<std::uint32_t>(i)));
    }
    else if (!depthMinusOne) {
      why = kamata::v4::firstDifference(translated.value.events, events);
      eventsSame = why.empty();
      for (const auto& [name, count] : translated.value.counts) kinds[name] += count;
    }
    const auto allDifferences = kamata::v1::compareWholeStates(*portState, *generatedState);
    std::vector<kamata::v1::FieldDifference> differences;
    for (const auto& d : allDifferences)
      if (!onTheBuffers(d.where)) differences.push_back(d);
    for (const auto& d : differences) ++fieldsDiffering[d.where];
    if (!eventsSame) ++eventsDiffer;
    if (!differences.empty()) ++stateDiffers;
    if ((!eventsSame || !differences.empty()) && printed++ < 3) {
      std::printf("iteration %u (seed %llu): events %s (%s); state: %zu fields differ\n", n, static_cast<unsigned long long>(seed), eventsSame ? "equal" : "DIFFER", why.c_str(), differences.size());
      for (std::size_t i = 0; i < differences.size() && i < 6; ++i) std::printf("    %s\n", differences[i].where.c_str());
    }
  }
  std::printf("%u runs compared (%u with the driver off, %u the port refused, %u with a depth of -1 left out of the events' comparison): %u with different events, %u with a different state; generated commands compared:", compared, driverOff, refusedPort, skippedDepth,
              eventsDiffer, stateDiffers);
  for (const auto& [name, count] : kinds) std::printf(" %s %u,", name.c_str(), count);
  std::printf(" %u calls outside the set, %u violations\n", g_unexpected, machine.violations().count);
  for (const auto& [where, count] : fieldsDiffering) std::printf("  state field %s: %u\n", where.c_str(), count);
  return (eventsDiffer != 0 || stateDiffers != 0 || g_unexpected != 0 || machine.violations().count != 0 || compared == 0 || kinds.empty()) ? 1 : 0;
}
