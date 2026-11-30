// The pad driver's words against the stock game's menu trace (register D67, K8 U0c part 2): the driver (src/sim: `presentPad`, `clearPad`, `stepPadMenuWords`) is run over the pad input of every tick of the
// trace and every word of both pad records is compared with the trace's, at every tick.
//
// What is fed. The trace holds both pad records (the block 0x368380, 0x120 bytes: port 1 at +0x90) as they stand at the end of each tick. The input of a tick is the record of that tick's own: whether a
// controller is plugged in (the record's first word is not zero: the SDK's state of the port, 0x2C6430), its type (+0x14) and its buttons held (+0x1C, the polled word the original's driver stores). The state the
// driver carries from a tick to the next is its own: it starts from the record of the trace's first tick and from then on it is only what the driver made from the ticks before, not read back from the trace.
// Compared, after each tick from the second: held +0x1C, previous +0x1E, pressed +0x20, released +0x22, repeat +0x24, the unchanged counter +0x26, the decision +0x44, the cancel +0x46 and the words +0x48, +0x4A
// (all 16 bits), for both ports.
//
// The trace is the stock game's, version 2 (docs/formats/MENU_TRACE.md), found under the folder KAMATA_MENU_TRACES (`k8-w1-v3/menu.kmtr`, else `k8-w1-v2/menu.kmtr`). Absent: skipped (exit 77), never passed.
// The same process then runs the negative control: the same comparison with a driver whose counter reads 41 where the game's reads 40 (the repeat's restart value), which must differ.
// (`--negative-control` runs only the control.)
// The trace holds no repeat of a held button (the cover line says 0): the counter's restart is what shows the 46-update rule here, and the V0 case covers the repeat word itself.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "menu/trace_reader.h"
#include "sim/pad_driver.h"
#include "sim/pad_menu_words.h"
#include "sim/pad_record.h"
#include "sim/pad_sample.h"

namespace {

using namespace kamata;

constexpr std::uint32_t kPadBlock = 0x368380;
constexpr std::size_t kPortStride = 0x90;

std::uint16_t le16(const std::vector<std::uint8_t>& b, std::size_t at) { return static_cast<std::uint16_t>(b[at] | (b[at + 1] << 8)); }
std::uint32_t le32(const std::vector<std::uint8_t>& b, std::size_t at) { return static_cast<std::uint32_t>(le16(b, at)) | (static_cast<std::uint32_t>(le16(b, at + 2)) << 16); }

// The trace's words of one port.
struct Record {
  std::uint32_t present, type;
  std::uint16_t held, previous, pressed, released, repeat, counter, decision, cancel, decisionB, cancelB;
};

Record recordOf(const std::vector<std::uint8_t>& block, std::size_t port) {
  const std::size_t b = port * kPortStride;
  return {le32(block, b),          le32(block, b + 0x14), le16(block, b + 0x1C), le16(block, b + 0x1E), le16(block, b + 0x20), le16(block, b + 0x22),
          le16(block, b + 0x24),   le16(block, b + 0x26), le16(block, b + 0x44), le16(block, b + 0x46), le16(block, b + 0x48), le16(block, b + 0x4A)};
}

// The driver's own state for one port: the race's record and the menus' words.
struct Port {
  sim::Pad pad{};
  sim::PadMenuWords words;
};

// The driver's step for a tick: what 0x20EDA8 does for a port, over the record of the tick as the input.
void drive(Port& port, const Record& input, bool wrongThreshold) {
  if (input.present == 0) {
    sim::clearPad(port.pad);
    sim::clearPadMenuWords(port.words);
    return;
  }
  sim::PadSample sample;
  sample.present = true;
  sample.type = static_cast<std::uint8_t>(input.type);
  sample.buttons = input.held;
  sim::presentPad(port.pad, sample);
  sim::stepPadMenuWords(port.words, port.pad);
  if (wrongThreshold && port.words.counter == sim::kPadRepeatRestart) port.words.counter = static_cast<std::uint16_t>(sim::kPadRepeatRestart + 1);   // the negative control's one-off threshold
}

struct Mismatch {
  std::uint32_t tick;
  std::size_t port;
  const char* word;
  unsigned expected, got;
};

// One run of the driver over every tick from the second, from the first tick's records, and what it counted.
struct Comparison {
  std::uint64_t compared = 0, presses = 0, repeats = 0, releases = 0, decisions = 0, cancels = 0, unplugged = 0, differences = 0;
  Mismatch first{};
};

Comparison compareTicks(const std::vector<menutest::TraceTick>& ticks, int block, bool wrongThreshold) {
  // The first tick's records are the state the driver starts from.
  std::array<Port, 2> ports;
  for (std::size_t p = 0; p < 2; ++p) {
    const Record start = recordOf(ticks[0].blocks[static_cast<std::size_t>(block)], p);
    if (start.present == 0) {
      sim::clearPad(ports[p].pad);
      continue;
    }
    ports[p].pad.connection = sim::kPresentedMode;
    ports[p].pad.scheme = start.type;
    ports[p].pad.buttons = start.held;
    ports[p].pad.lastButtons = start.previous;
    ports[p].words = {start.pressed, start.released, start.repeat, start.counter, start.decision, start.cancel, start.decisionB, start.cancelB};
  }

  Comparison c;
  for (std::size_t t = 1; t < ticks.size(); ++t) {
    for (std::size_t p = 0; p < 2; ++p) {
      const Record in = recordOf(ticks[t].blocks[static_cast<std::size_t>(block)], p);
      drive(ports[p], in, wrongThreshold);
      const sim::Pad& pad = ports[p].pad;
      const sim::PadMenuWords& w = ports[p].words;
      const struct {
        const char* name;
        unsigned expected, got;
      } words[] = {{"held +0x1C", in.held, pad.buttons},       {"previous +0x1E", in.previous, pad.lastButtons},  {"pressed +0x20", in.pressed, pad.pressedButtons},
                   {"released +0x22", in.released, w.released}, {"repeat +0x24", in.repeat, w.repeat},          {"counter +0x26", in.counter, w.counter},
                   {"decision +0x44", in.decision, w.decision}, {"cancel +0x46", in.cancel, w.cancel},          {"decisionB +0x48", in.decisionB, w.decisionB},
                   {"cancelB +0x4A", in.cancelB, w.cancelB},    {"pressed (words) +0x20", in.pressed, w.pressed}};
      for (const auto& word : words) {
        ++c.compared;
        if (word.expected != word.got) {
          if (c.differences++ == 0) c.first = {ticks[t].counter, p, word.name, word.expected, word.got};
        }
      }
      if (in.present == 0) ++c.unplugged;
      if (in.pressed != 0) ++c.presses;
      if (in.repeat != 0 && in.repeat != in.pressed) ++c.repeats;
      if (in.released != 0) ++c.releases;
      if (in.decision != 0) ++c.decisions;
      if (in.cancel != 0) ++c.cancels;
    }
  }
  return c;
}

}  // namespace

int main(int argc, char** argv) {
  const bool negativeOnly = argc > 1 && std::strcmp(argv[1], "--negative-control") == 0;
  const char* folder = std::getenv("KAMATA_MENU_TRACES");
  if (!folder) {
    std::printf("pad_menu_trace: SKIPPED, KAMATA_MENU_TRACES is not set\n");
    return 77;
  }
  std::string path;
  for (const char* name : {"k8-w1-v3", "k8-w1-v2"}) {
    const std::string candidate = std::string(folder) + "/" + name + "/menu.kmtr";
    if (std::ifstream(candidate).good()) {
      path = candidate;
      break;
    }
  }
  if (path.empty()) {
    std::printf("pad_menu_trace: SKIPPED, no k8-w1-v3 or k8-w1-v2 trace under %s\n", folder);
    return 77;
  }
  menutest::MenuTrace trace;
  std::string error;
  if (!trace.open(path, error)) {
    std::printf("pad_menu_trace: FAIL, %s\n", error.c_str());
    return 2;
  }
  const int block = trace.blockIndex(kPadBlock);
  if (block < 0 || trace.blockInfo()[static_cast<std::size_t>(block)].length < 2 * kPortStride) {
    std::printf("pad_menu_trace: FAIL, the trace does not hold the pad records\n");
    return 2;
  }
  std::vector<menutest::TraceTick> ticks;
  menutest::MenuTrace::Before before;
  if (!trace.readSpan(trace.firstTick(), trace.lastTick(), ticks, before, error) || ticks.size() < 2) {
    std::printf("pad_menu_trace: FAIL, %s\n", error.empty() ? "the trace holds no ticks" : error.c_str());
    return 2;
  }

  // The comparison, unless only the control was asked for: every word equal at every tick.
  bool passed = true;
  if (!negativeOnly) {
    const Comparison c = compareTicks(ticks, block, false);
    std::printf("pad_menu_trace: %s, %zu ticks (%u to %u), %llu words compared, %llu differ; cover (both ports): %llu ticks with a press, %llu with a repeat, %llu with a release, %llu decisions, %llu cancels, %llu unplugged\n",
                path.c_str(), ticks.size() - 1, ticks[1].counter, ticks.back().counter, static_cast<unsigned long long>(c.compared), static_cast<unsigned long long>(c.differences),
                static_cast<unsigned long long>(c.presses), static_cast<unsigned long long>(c.repeats), static_cast<unsigned long long>(c.releases), static_cast<unsigned long long>(c.decisions),
                static_cast<unsigned long long>(c.cancels), static_cast<unsigned long long>(c.unplugged));
    if (c.differences != 0) std::printf("first difference: tick %u port %zu %s: the trace has 0x%X, the driver 0x%X\n", c.first.tick, c.first.port, c.first.word, c.first.expected, c.first.got);
    passed = c.differences == 0;
  }
  // The negative control: the one-off threshold must make the comparison differ.
  const Comparison control = compareTicks(ticks, block, true);
  if (control.differences != 0)
    std::printf("negative control: the comparison noticed the changed threshold (first at tick %u port %zu %s)\n", control.first.tick, control.first.port, control.first.word);
  else
    std::printf("negative control: FAIL, the changed threshold was not noticed\n");
  return passed && control.differences != 0 ? 0 : 1;
}
