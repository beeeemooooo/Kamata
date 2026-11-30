// V0 for the pad record's menu words (src/sim/pad_menu_words.h, register D67, K8 U0c part 2): Fukami's generated `0x20FA88` (the record's history: the buttons let go, the pressed-or-repeat word, the unchanged
// counter, the decision and the cancel) compiled in place and run under Kamata's execution layer (tests/v0/ee) on a fuzzed record, against `stepPadMenuWords`. Built only with -DKAMATA_FUKAMI_DIR.
//
// The record is 0x90 bytes of noise with the words the function reads set: the pad mode (+0x10), the controller's type (+0x14), the buttons held (+0x1C) and last tick's (+0x1E) and the unchanged counter
// (+0x26). The buttons are equal in a third of the cases (the counter's branch), a single bit apart in a fifth, otherwise random; the counter is random below 60 in most cases, around the threshold (43 to
// 47) in a fifth and any 16-bit value in the rest; the type is 0 to 4 and sometimes any word. Compared after the call: the words the port makes (+0x20, +0x22, +0x24, +0x26, +0x44, +0x46, +0x48, +0x4A) and the
// two button words, which the function leaves as they were (outside the pad mode 5). Not run, by design: the pad mode 5 (+0x10 == 5, the head that makes the buttons from the analog bytes: not ported, the host
// presents mode 4), which the generator never produces; the wheel's own words (+0x65 to +0x67, +0x6E, +0x76 to +0x7E, +0x84 to +0x88), which the function writes for a record of type 4 and the port leaves out (D67).
// Two wrong ports (the counter reading 41 where the restart value is 40, the cancel taken from the wrong button for type 3) must be caught.
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "ps2_runtime_macros.h"  // Kamata's layer, tests/v0/ee

#include "sim/pad_menu_words.h"
#include "v0.h"

void sub_0020FA88_0x20fa88(uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);

namespace {

using namespace kamata;
using namespace kamata::v0;

PS2Runtime g_rt;

constexpr std::uint32_t kRecord = 0x00368380u;
constexpr std::uint32_t kRecordBytes = 0x90;

enum class Port { Real, WrongRepeatRestart, WrongCancelBit };

std::uint16_t rd16(const GuestMem& mem, std::uint32_t at) { std::uint16_t v; std::memcpy(&v, mem.base() + at, 2); return v; }
void wr16(GuestMem& mem, std::uint32_t at, std::uint16_t v) { std::memcpy(mem.base() + at, &v, 2); }

struct Input {
  std::uint32_t mode, type;
  std::uint16_t held, last, counter;
};

Input makeInput(Rng& rng) {
  Input in{};
  static const std::uint32_t modes[] = {0u, 1u, 2u, 3u, 4u, 6u, 7u, 0x300u, 0xFFFFFFFFu};   // never 5
  in.mode = modes[rng.below(9)];
  in.type = rng.below(8) == 0 ? rng.u32() : rng.below(5);
  in.held = static_cast<std::uint16_t>(rng.u32());
  switch (rng.below(5)) {
    case 0: case 1: in.last = in.held; break;
    case 2: in.last = static_cast<std::uint16_t>(in.held ^ (1u << rng.below(16))); break;
    default: in.last = static_cast<std::uint16_t>(rng.u32()); break;
  }
  if (rng.below(4) == 0) in.held = rng.below(2) == 0 ? 0 : in.held;   // idle pads
  switch (rng.below(5)) {
    case 0: in.counter = static_cast<std::uint16_t>(43 + rng.below(5)); break;
    case 1: in.counter = static_cast<std::uint16_t>(rng.u32()); break;
    default: in.counter = static_cast<std::uint16_t>(rng.below(60)); break;
  }
  return in;
}

void prepare(GuestMem& mem, const Input& in, Rng& noise) {
  mem.fill_noise(kRecord, kRecordBytes, noise);
  mem.write32(kRecord + 0x10, in.mode);
  mem.write32(kRecord + 0x14, in.type);
  wr16(mem, kRecord + 0x1C, in.held);
  wr16(mem, kRecord + 0x1E, in.last);
  wr16(mem, kRecord + 0x26, in.counter);
}

sim::PadMenuWords portOf(const Input& in, Port variant) {
  sim::PadMenuWords w;
  w.counter = in.counter;
  sim::stepPadMenuWords(w, in.held, in.last, in.type);
  if (variant == Port::WrongRepeatRestart && w.counter == sim::kPadRepeatRestart) w.counter = 41;
  if (variant == Port::WrongCancelBit) {
    w.cancel = static_cast<std::uint16_t>(w.pressed & 0x10);
    w.cancelB = w.cancel;
  }
  return w;
}

struct Totals {
  std::uint64_t cases = 0, mismatches = 0, repeats = 0, wheelCancel = 0, equalButtons = 0, presses = 0;
  bool shown = false;
};

void run(Port variant, std::uint64_t count, std::uint64_t seed, Totals& totals) {
  GuestMem mem;
  Rng rng(seed), noise(seed ^ 0x5A5A5A5Aull);
  for (std::uint64_t i = 0; i < count; ++i) {
    const Input in = makeInput(rng);
    prepare(mem, in, noise);
    R5900Context ctx;
    SET_GPR_U32(&ctx, 4, kRecord);
    SET_GPR_U32(&ctx, 28, 0x00400000u);
    SET_GPR_U32(&ctx, 29, 0x00280000u);
    SET_GPR_U32(&ctx, 31, 0x20EFA0u);
    sub_0020FA88_0x20fa88(mem.base(), &ctx, &g_rt);

    const sim::PadMenuWords w = portOf(in, variant);
    const struct {
      const char* name;
      std::uint32_t at;
      std::uint16_t port;
    } fields[] = {{"held +0x1C", 0x1C, in.held},          {"last +0x1E", 0x1E, in.last},  {"pressed +0x20", 0x20, w.pressed},     {"released +0x22", 0x22, w.released},
                  {"repeat +0x24", 0x24, w.repeat},        {"counter +0x26", 0x26, w.counter}, {"decision +0x44", 0x44, w.decision}, {"cancel +0x46", 0x46, w.cancel},
                  {"decisionB +0x48", 0x48, w.decisionB},  {"cancelB +0x4A", 0x4A, w.cancelB}};
    ++totals.cases;
    for (const auto& f : fields) {
      const std::uint16_t reference = rd16(mem, kRecord + f.at);
      if (reference != f.port) {
        if (!totals.shown && variant == Port::Real) {
          std::printf("FAIL case %llu (seed %llu): %s: generated 0x%X, port 0x%X; mode %u type %u held 0x%X last 0x%X counter %u\n", static_cast<unsigned long long>(i),
                      static_cast<unsigned long long>(seed), f.name, reference, f.port, in.mode, in.type, in.held, in.last, in.counter);
          totals.shown = true;
        }
        ++totals.mismatches;
        break;
      }
    }
    if (rd16(mem, kRecord + 0x24) != rd16(mem, kRecord + 0x20)) ++totals.repeats;
    if (in.type == sim::kPadCancelWheelType && rd16(mem, kRecord + 0x46) != 0) ++totals.wheelCancel;
    if (in.held == in.last) ++totals.equalButtons;
    if (rd16(mem, kRecord + 0x20) != 0) ++totals.presses;
  }
}

}  // namespace

int main() {
  Totals real;
  run(Port::Real, 1500000, 0x20FA8800ull, real);
  Totals wrongRepeat, wrongCancel;
  run(Port::WrongRepeatRestart, 50000, 0x20FA8801ull, wrongRepeat);
  run(Port::WrongCancelBit, 50000, 0x20FA8802ull, wrongCancel);
  std::printf("v0_pad_words: %llu cases, %llu differ; cover: %llu with equal buttons, %llu with a press, %llu with a repeat, %llu cancels of type 3\n", static_cast<unsigned long long>(real.cases),
              static_cast<unsigned long long>(real.mismatches), static_cast<unsigned long long>(real.equalButtons), static_cast<unsigned long long>(real.presses),
              static_cast<unsigned long long>(real.repeats), static_cast<unsigned long long>(real.wheelCancel));
  std::printf("wrong ports caught: repeat restart %llu of %llu, cancel bit %llu of %llu\n", static_cast<unsigned long long>(wrongRepeat.mismatches), static_cast<unsigned long long>(wrongRepeat.cases),
              static_cast<unsigned long long>(wrongCancel.mismatches), static_cast<unsigned long long>(wrongCancel.cases));
  std::printf("violations of the layer: %u\n", g_rt.violations.count);
  const bool caught = wrongRepeat.mismatches > 0 && wrongCancel.mismatches > 0;
  return real.mismatches == 0 && caught && g_rt.violations.count == 0 ? 0 : 1;
}
