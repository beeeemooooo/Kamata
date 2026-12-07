// menu_music_room_trace: the music player's machine (src/ui/menu/screens/music_room/music_room_machine.h) against the oracle's menu trace (docs/status/k8/music-player.md, Tests). From the words the trace holds at
// the tick before the span, the machine runs once a tick where the game called 0x2A5C70, under the trace's pad word, and each tick is compared: its answer with 0x2A5C70's return, its sound calls and random draws
// (those made from the player's code, 0x2A3E78 to 0x2A6058) with the trace's in order and with their arguments, and its words (0x3343E8 to 0x33445C), lists, pair handle and stream word with the trace's blocks
// at the tick's end. The queries the game logs are answered with what they returned; the two it does not log (0x299388, the ramp table's word) with the argument of the call that consumes them; the library's
// `rand` with the draw the trace recorded (its state before the draw). Data tier: the traces under KAMATA_MENU_TRACES and the executable (KAMATA_MENU_EXE or KAMATA_DISC_FOLDER); absent, exit 77.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "core/library_random.h"
#include "menu/exe_image.h"
#include "menu/trace_reader.h"
#include "ui/menu/screens/music_room/music_room_draw.h"
#include "ui/menu/screens/music_room/music_room_machine.h"
#include "ui/menu/screens/music_room/music_room_tracks.h"

namespace {

using kamata::menutest::ExeImage;
using kamata::menutest::MenuTrace;
using kamata::menutest::TraceTick;
namespace room = kamata::ui::menu::music_room;

constexpr std::uint32_t kPlayerCodeFirst = 0x2A3E78, kPlayerCodeEnd = 0x2A6058;
constexpr std::uint32_t kMachineEntry = 0x2A5C70, kMusicStop = 0x2A13A0;
// The player's own functions the trace logs (their calls are the machine's inside, not its outside).
constexpr std::uint32_t kInternal[] = {0x2A5C70, 0x2A4970, 0x2A4360, 0x2A4858, 0x2A3F70, 0x2A3E98, 0x2A40C0, 0x2A4328};

// The pair's handle (0x334C9C) is in no block (the trace's block at 0x334BBC is the indirect colour table): it is checked as the argument of 0x2A0580.
constexpr std::uint32_t kWordsBlock = 0x3343C0, kListsBlock = 0x1DA9130, kStreamBlock = 0x1E37440, kLevelBlock = 0x1E36780, kCountBlock = 0x1E2F47C, kPadBlock = 0x368380;
constexpr std::uint32_t kPadOffset = 0x20;

// One call or draw the oracle made from the player's code.
struct Expected {
  bool draw = false;
  std::uint32_t address = 0;
  std::vector<std::uint32_t> ints;
  std::uint32_t v0 = 0;
  std::uint32_t site = 0;   // the overlay's calls: the return address
  std::uint32_t f0 = 0;     // and a float result's bits
  bool hasPointed = false;  // and what the oracle read behind its first pointer (a text's string)
  std::vector<std::uint8_t> pointed;
};

Expected expectedCall(bool draw, std::uint32_t address, const std::vector<std::uint32_t>& ints, std::uint32_t v0) {
  Expected e;
  e.draw = draw;
  e.address = address;
  e.ints = ints;
  e.v0 = v0;
  return e;
}

std::string hex(std::uint32_t v) {
  char b[16];
  std::snprintf(b, sizeof b, "0x%X", v);
  return b;
}

class TraceSound final : public room::MusicRoomSound {
 public:
  std::deque<Expected> expected;
  std::int32_t levels[2] = {0, 0};
  std::string error;

  void rampTo(std::int32_t ramp, std::int32_t target, std::int32_t frames) override { call(0x294D40, {ramp, target, frames}); }
  void rampSet(std::int32_t ramp, std::int32_t level) override { call(0x294D20, {ramp, level}); }
  std::int32_t rampLevel(std::int32_t ramp) override { return static_cast<std::int32_t>(call(0x294E68, {ramp})); }
  std::int32_t optionLevel(std::int32_t ramp) override { return consumed(0x294D20, ramp); }
  std::int32_t levelWord(std::int32_t index) override { return levels[index & 1]; }
  std::int32_t musicCeiling() override { return consumed(0x294D40, 2); }
  std::int32_t startPair(std::int32_t first, std::int32_t second, std::int32_t volume, std::int32_t secondVolume, std::int32_t ramp) override {
    return static_cast<std::int32_t>(call(0x2A0460, {first, second, volume, secondVolume, ramp}));
  }
  bool pairPlaying(std::int32_t handle) override { return call(0x2A0580, {handle}) != 0; }
  void stopPair() override { call(0x2A0558, {}); }
  void stopGameSound() override { call(0x2A0898, {}); }
  bool playing() override { return call(0x2A0818, {}) != 0; }
  void soundStart(std::int32_t id, std::int32_t volume, std::int32_t ramp) override { call(0x2A0A50, {id, volume, ramp}); }
  void musicStart(std::int32_t stream, bool paused) override { call(0x2A1118, {stream, paused ? 1 : 0}); }
  bool musicReady() override { return call(0x2A1340, {}) != 0; }
  void musicGo() override { call(0x2A1360, {}); }
  void musicStop() override { call(0x2A13A0, {}); }
  bool clipBufferHeld() override { return call(0x2A0F20, {}) != 0; }
  void clipBufferTake(std::int32_t pages, std::int32_t) override { call(0x2A0F88, {pages}); }
  void streamsSetUp(std::int32_t word) override { call(0x2A0E48, {word}); }
  void reverbDepth(std::int32_t half, std::int32_t first, std::int32_t second, std::int32_t mode) override { call(0x295C58, {half, first, second, mode}); }
  void streamWait() override {}            // 0x29A508: not logged
  void stopVoices(std::int32_t) override {}   // 0x298C38: not logged
  void releaseBanks(std::int32_t set) override { call(0x29FE60, {set}); }
  std::int32_t random() override {
    if (!error.empty()) return 0;
    if (expected.empty() || !expected.front().draw) {
      fail("the machine drew a random number, the oracle " + (expected.empty() ? std::string("made nothing more") : "called " + hex(expected.front().address)));
      return 0;
    }
    const std::uint32_t before = expected.front().v0;
    expected.pop_front();
    return static_cast<std::int32_t>(kamata::core::nextLibraryRandom(before).value);
  }

 private:
  void fail(const std::string& why) {
    if (error.empty()) error = why;
  }
  std::uint32_t call(std::uint32_t address, std::vector<std::int32_t> args) {
    if (!error.empty()) return 0;
    if (expected.empty()) {
      fail("the machine called " + hex(address) + ", the oracle made nothing more");
      return 0;
    }
    const Expected want = expected.front();
    if (want.draw || want.address != address) {
      fail("the machine called " + hex(address) + ", the oracle " + (want.draw ? std::string("drew a random number") : "called " + hex(want.address)));
      return 0;
    }
    for (std::size_t i = 0; i < args.size(); ++i) {
      const std::uint32_t got = static_cast<std::uint32_t>(args[i]);
      if (i >= want.ints.size() || want.ints[i] != got) {
        fail(hex(address) + " argument " + std::to_string(i) + ": the machine " + hex(got) + ", the oracle " + (i < want.ints.size() ? hex(want.ints[i]) : std::string("none")));
        return 0;
      }
    }
    expected.pop_front();
    return want.v0;
  }
  // A query the trace does not log, answered with the second argument of the call that consumes it (which must come next, with `first` as its first argument).
  std::int32_t consumed(std::uint32_t consumer, std::int32_t first) {
    if (!error.empty()) return 0;
    if (expected.empty() || expected.front().draw || expected.front().address != consumer || expected.front().ints.size() < 2 ||
        expected.front().ints[0] != static_cast<std::uint32_t>(first)) {
      fail("an unlogged query is not followed by " + hex(consumer) + "(" + std::to_string(first) + ", ...)");
      return 0;
    }
    return static_cast<std::int32_t>(expected.front().ints[1]);
  }
};

// The overlay's calls (music_room_draw.h) against the oracle's primitive calls made from the drawing's code, in order, at the same sites and with the same arguments; the queries (colour, text width, gauge)
// answered with what the oracle's returned. A text the game builds on its stack is passed as a stack address: its address is not compared, but every text's string is, resolved from the executable here (`textOf`,
// independent of the kit's adapter) and compared with what the oracle read behind the pointer.
class TracePainter final : public room::MusicRoomPainter {
 public:
  TracePainter(std::deque<Expected> calls, const ExeImage& exe) : expected(std::move(calls)), exe_(exe) {}
  std::deque<Expected> expected;
  std::string error;
  int compared = 0;
  int texts = 0;   // the strings compared

  std::uint32_t colour(std::uint32_t site, std::int32_t id) override { return call(site, 0x258048, {u(id)}); }
  std::int32_t textWidth(std::uint32_t site, std::int32_t font, const room::RoomText& text) override {
    checkText(site, text);
    return static_cast<std::int32_t>(call(site, 0x250788, {u(font), textWord(text)}, textMask(1, text)));
  }
  void textShadow(std::uint32_t site, std::int32_t font, std::int32_t x, std::int32_t y, const room::RoomText& text, std::uint32_t shadow, std::uint32_t colour) override {
    checkText(site, text);
    call(site, 0x250720, {u(font), u(x), u(y), textWord(text), shadow, colour}, textMask(3, text));
  }
  void gradientLine(std::uint32_t site, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::uint32_t c0, std::uint32_t c1, std::uint32_t tint) override {
    call(site, 0x259920, {u(x0), u(y0), u(x1), u(y1), c0, c1, tint});
  }
  void arrow(std::uint32_t site, std::int32_t x, std::int32_t y, std::int32_t size, std::int32_t direction, std::uint32_t colour) override { call(site, 0x274810, {u(x), u(y), u(size), u(direction), colour}); }
  float gauge(std::uint32_t site, std::int32_t value, std::int32_t maximum, std::int32_t scale) override {
    call(site, 0x2583F0, {u(value), u(maximum), u(scale)});
    float f = 0.0f;
    std::memcpy(&f, &lastF0_, sizeof f);
    return f;
  }
  void fill(std::uint32_t site, std::uint32_t rect, std::uint32_t colour, std::uint32_t tint, std::int32_t flag) override { call(site, 0x2599F0, {rect, colour, tint, u(flag)}); }
  void packet(std::uint32_t site, std::int32_t kind) override { call(site, 0x258350, {u(kind)}); }
  void helper(std::uint32_t site, std::uint32_t address, std::initializer_list<std::uint32_t> ints) override {
    if (address == 0x258298 && site == 0x2A5C1C) return;   // the closing tail call: not logged
    call(site, address, std::vector<std::uint32_t>(ints));
  }
  std::uint32_t exeWord(std::uint32_t address) override { return exe_.u32(address); }

 private:
  static std::uint32_t u(std::int32_t v) { return static_cast<std::uint32_t>(v); }
  static std::uint32_t textWord(const room::RoomText& text) { return text.kind == room::RoomText::Kind::Exe ? text.address : 0; }
  static std::uint32_t textMask(std::size_t index, const room::RoomText& text) { return text.kind == room::RoomText::Kind::Exe ? 0 : 1u << index; }
  void fail(const std::string& why) {
    if (error.empty()) error = why;
  }
  std::string exeString(std::uint32_t address) const {
    std::string s;
    for (; s.size() < 256; ++address) {
      const std::uint8_t c = exe_.u8(address);
      if (c == 0) break;
      s.push_back(static_cast<char>(c));
    }
    return s;
  }
  // The game's `sprintf` for the formats the overlay uses: %d with an optional '0' flag and width, %s, %%.
  std::string format(std::uint32_t address, std::uint32_t value) const {
    const std::string f = exeString(address);
    std::string out;
    for (std::size_t i = 0; i < f.size(); ++i) {
      if (f[i] != '%') {
        out.push_back(f[i]);
        continue;
      }
      const bool zero = i + 1 < f.size() && f[i + 1] == '0';
      if (zero) ++i;
      int width = 0;
      while (i + 1 < f.size() && f[i + 1] >= '0' && f[i + 1] <= '9') width = width * 10 + (f[++i] - '0');
      const char conv = i + 1 < f.size() ? f[++i] : '\0';
      if (conv == 'd') {
        char b[32];
        std::snprintf(b, sizeof b, zero ? "%0*d" : "%*d", width, static_cast<std::int32_t>(value));
        out += b;
      } else if (conv == 's') {
        out += exeString(value);
      } else if (conv == '%') {
        out.push_back('%');
      } else {
        return "(format " + hex(address) + " has %" + std::string(1, conv) + ")";
      }
    }
    return out;
  }
  std::string plainText(room::RoomText::Kind kind, std::uint32_t address, std::uint32_t value) {
    using Kind = room::RoomText::Kind;
    switch (kind) {
      case Kind::Exe:
      case Kind::Copy: return exeString(address);
      case Kind::Number:
      case Kind::Quoted: return format(address, value);
      case Kind::Inline: {
        auto found = labels_.find(address);
        if (found == labels_.end()) found = labels_.emplace(address, kamata::menutest::readInlineLabels(exe_, address)).first;
        return value >= 1 && value <= found->second.size() ? found->second[value - 1] : std::string("(no slot)");
      }
      case Kind::Cut: break;
    }
    return "(cut of a cut)";
  }
  std::string textOf(const room::RoomText& text) {
    if (text.kind != room::RoomText::Kind::Cut) return plainText(text.kind, text.address, text.value);
    std::string s = plainText(text.inner, text.address, text.value);
    if (s.size() > text.length) s.resize(text.length);
    return s;
  }
  void checkText(std::uint32_t site, const room::RoomText& text) {
    if (!error.empty() || expected.empty() || !expected.front().hasPointed) return;
    const std::vector<std::uint8_t>& bytes = expected.front().pointed;
    std::string theirs(bytes.begin(), bytes.end());
    if (!theirs.empty() && theirs.back() == '\0') theirs.pop_back();
    std::string ours = textOf(text);
    if (!bytes.empty() && bytes.back() != 0 && ours.size() > bytes.size()) ours.resize(bytes.size());   // the trace's cap
    if (ours != theirs) {
      fail("the text at " + hex(site) + ": ours '" + ours + "', the oracle's '" + theirs + "'");
      return;
    }
    ++texts;
  }
  std::uint32_t call(std::uint32_t site, std::uint32_t address, std::vector<std::uint32_t> args, std::uint32_t skipMask = 0) {
    if (!error.empty()) return 0;
    if (expected.empty()) {
      fail("the overlay called " + hex(address) + " at " + hex(site) + ", the oracle drew nothing more");
      return 0;
    }
    const Expected want = expected.front();
    if (want.address != address || want.site != site) {
      fail("the overlay called " + hex(address) + " at " + hex(site) + ", the oracle " + hex(want.address) + " at " + hex(want.site));
      return 0;
    }
    for (std::size_t i = 0; i < args.size(); ++i) {
      if ((skipMask >> i) & 1u) continue;
      if (i >= want.ints.size() || want.ints[i] != args[i]) {
        fail(hex(address) + " at " + hex(site) + " argument " + std::to_string(i) + ": the overlay " + hex(args[i]) + ", the oracle " + (i < want.ints.size() ? hex(want.ints[i]) : std::string("none")));
        return 0;
      }
    }
    expected.pop_front();
    ++compared;
    lastF0_ = want.f0;
    return want.v0;
  }
  const ExeImage& exe_;
  std::map<std::uint32_t, std::vector<std::string>> labels_;
  std::uint32_t lastF0_ = 0;
};

// The primitive calls of a tick made from the overlay's code (`0x2A4BB0` to `0x2A5C70`), without the text wrappers `0x2A4F80` and `0x2A5000` (their calls are the overlay's, a tail call each) and the
// text routine's own inner draw `0x250458`.
std::deque<Expected> drawsOf(const MenuTrace& trace, const TraceTick& tick) {
  constexpr std::uint32_t kDrawFirst = 0x2A4BB0, kDrawEnd = 0x2A5C70;
  std::deque<Expected> out;
  for (const auto& c : tick.calls) {
    if (c.returnAddress < kDrawFirst || c.returnAddress >= kDrawEnd) continue;
    const std::uint32_t address = trace.functions()[c.function].address;
    if (address == 0x2A4F80 || address == 0x2A5000 || address == 0x250458) continue;
    Expected e = expectedCall(false, address, c.ints, c.v0);
    e.site = c.returnAddress;
    e.f0 = c.f0;
    if (!c.pointed.empty()) {
      e.hasPointed = true;
      e.pointed = c.pointed[0];
    }
    out.push_back(e);
  }
  return out;
}

struct Blocks {
  int words = -1, lists = -1, stream = -1, level = -1, count = -1, pad = -1;
};

std::uint32_t wordAt(const std::vector<std::uint8_t>& block, std::uint32_t offset) {
  std::uint32_t v = 0;
  std::memcpy(&v, block.data() + offset, sizeof v);
  return v;
}

// The machine's state from a tick's blocks; the pair's handle is `pair` (not in the trace's blocks).
room::MusicRoom roomFrom(const TraceTick& tick, const Blocks& b, std::int32_t pair) {
  room::MusicRoom r;
  r.trackPair = pair;
  std::memcpy(&r, tick.blocks[b.words].data() + (room::kRoomFirstAddress - kWordsBlock), room::kRoomWords * sizeof(std::uint32_t));
  std::memcpy(r.listA.data(), tick.blocks[b.lists].data(), 16);
  std::memcpy(r.listB.data(), tick.blocks[b.lists].data() + 16, 16);
  r.streamMode = tick.blocks[b.stream][0];
  return r;
}

// What differs between the machine's state and the trace's at a tick's end, or empty.
std::string compare(const room::MusicRoom& got, const room::MusicRoom& want) {
  const auto g = room::roomWords(got), w = room::roomWords(want);
  for (std::size_t i = 0; i < room::kRoomWords; ++i) {
    if (g[i] != w[i]) return "word " + hex(room::kRoomFirstAddress + static_cast<std::uint32_t>(4 * i)) + ": the machine " + hex(g[i]) + ", the oracle " + hex(w[i]);
  }
  if (got.listA != want.listA) return "list 0x1DA9130 differs";
  if (got.listB != want.listB) return "list 0x1DA9140 differs";
  if ((got.streamMode & 0xFF) != (want.streamMode & 0xFF)) return "stream word 0x1E37440: the machine " + hex(static_cast<std::uint32_t>(got.streamMode)) + ", the oracle " + hex(static_cast<std::uint32_t>(want.streamMode));
  return {};
}

bool internal(std::uint32_t address) {
  for (const std::uint32_t a : kInternal) {
    if (a == address) return true;
  }
  return false;
}

// The oracle's calls and draws of a tick made from the player's code, and whether (and with what return) it called the machine's entry.
// `outsideStop`: the music was stopped from outside the player's code (the demo's fade), which sets the stream word to 0xFF.
std::deque<Expected> expectedOf(const MenuTrace& trace, const TraceTick& tick, bool& called, std::uint32_t& answer, bool& outsideStop) {
  std::deque<Expected> out;
  called = false;
  outsideStop = false;
  for (const auto& e : tick.events) {
    if (e.isDraw) {
      const auto& d = tick.draws[e.index];
      if (d.returnAddress >= kPlayerCodeFirst && d.returnAddress < kPlayerCodeEnd) out.push_back(expectedCall(true, 0, {}, d.stateBefore));
      continue;
    }
    const auto& c = tick.calls[e.index];
    const auto& f = trace.functions()[c.function];
    if (f.address == kMachineEntry) {
      called = true;
      answer = c.v0;
    }
    if (c.returnAddress < kPlayerCodeFirst || c.returnAddress >= kPlayerCodeEnd) {
      if (f.address == kMusicStop) outsideStop = true;
      continue;
    }
    if ((f.kind != 'S' && f.kind != 'V') || internal(f.address)) continue;
    out.push_back(expectedCall(false, f.address, c.ints, c.v0));
  }
  return out;
}

// The track pair's handle a span starts with (a span that starts inside a track): the argument of the track chain's first 0x2A0580, unless the machine starts a pair (0x2A0460) before it. 0 when neither.
std::int32_t firstTrackPair(const MenuTrace& trace, const std::vector<TraceTick>& ticks) {
  constexpr std::uint32_t kChainFirst = 0x2A4360, kChainEnd = 0x2A4768;
  for (const TraceTick& tick : ticks) {
    for (const auto& c : tick.calls) {
      if (c.returnAddress < kChainFirst || c.returnAddress >= kChainEnd) continue;
      const std::uint32_t address = trace.functions()[c.function].address;
      if (address == 0x2A0460) return 0;
      if (address == 0x2A0580 && !c.ints.empty()) return static_cast<std::int32_t>(c.ints[0]);
    }
  }
  return 0;
}

// Runs one span; returns 0 when every tick agrees, 1 at the first difference, 77 when the trace is absent.
int runSpan(const std::string& folder, const char* name, std::uint32_t from, std::uint32_t to, const ExeImage& exe) {
  std::array<std::int32_t, 2> bases = {-1, -1};   // the level words 0x1E36780 and 0x1E36784 at the span's first tick
  MenuTrace trace;
  std::string error;
  const std::string path = folder + "/probe/" + name + "/menu.kmtr";
  if (!trace.open(path, error)) {
    std::printf("menu_music_room_trace %s: SKIPPED, %s\n", name, error.c_str());
    return 77;
  }
  if (from <= trace.firstTick()) from = trace.firstTick() + 1;
  Blocks b;
  b.words = trace.blockIndex(kWordsBlock);
  b.lists = trace.blockIndex(kListsBlock);
  b.stream = trace.blockIndex(kStreamBlock);
  b.level = trace.blockIndex(kLevelBlock);
  b.count = trace.blockIndex(kCountBlock);
  b.pad = trace.blockIndex(kPadBlock);
  if (b.words < 0 || b.lists < 0 || b.stream < 0 || b.level < 0 || b.count < 0 || b.pad < 0) {
    std::printf("menu_music_room_trace %s: FAILED, the trace lacks one of the player's blocks\n", name);
    return 1;
  }
  std::vector<TraceTick> ticks;
  MenuTrace::Before before;
  if (!trace.readSpan(from, to, ticks, before, error) || !before.hasEntry) {
    std::printf("menu_music_room_trace %s: FAILED, %s\n", name, error.empty() ? "no entry tick" : error.c_str());
    return 1;
  }
  room::MusicRoom machine = roomFrom(before.entry, b, firstTrackPair(trace, ticks));
  int calls = 0;
  long long drawCalls = 0, textsCompared = 0;
  int presses[5] = {};   // Circle, Start, Up/Down, Left, Right: what the span exercised
  for (const TraceTick& tick : ticks) {
    TraceSound sound;
    bool called = false;
    bool outsideStop = false;
    std::uint32_t answer = 0;
    sound.expected = expectedOf(trace, tick, called, answer, outsideStop);
    sound.levels[0] = static_cast<std::int32_t>(wordAt(tick.blocks[b.level], 0));
    sound.levels[1] = static_cast<std::int32_t>(wordAt(tick.blocks[b.level], 4));
    // The product answers these two words with a constant, the level tables' step 12 (`SoundFn::RampBase`): the game writes them once, in the driver's set-up (0x29C130), never from the options. So they must
    // not change over a span.
    if (bases[0] < 0) bases = {sound.levels[0], sound.levels[1]};
    for (int r = 0; r < 2; ++r) {
      if (sound.levels[r] != bases[static_cast<std::size_t>(r)]) {
        std::printf("menu_music_room_trace %s: FAILED at tick %u, the level word %d moved from 0x%X to 0x%X\n", name, static_cast<unsigned>(tick.counter), r,
                    static_cast<unsigned>(bases[static_cast<std::size_t>(r)]), static_cast<unsigned>(sound.levels[r]));
        return 1;
      }
    }
    const std::string at = std::string("menu_music_room_trace ") + name + ": FAILED at tick " + std::to_string(tick.counter) + ", ";
    if (called) {
      ++calls;
      std::uint16_t pad = 0;
      std::memcpy(&pad, tick.blocks[b.pad].data() + kPadOffset, sizeof pad);
      const std::uint16_t bits[5] = {room::kPadCircle, room::kPadStart, room::kPadUpDown, room::kPadLeft, room::kPadRight};
      for (int i = 0; i < 5; ++i) presses[i] += (pad & bits[i]) != 0 ? 1 : 0;
      const room::MusicRoomTracks tracks = room::readTracks(exe, static_cast<std::int32_t>(wordAt(tick.blocks[b.count], 0)));
      room::stepPanelFade(machine);
      TracePainter painter(drawsOf(trace, tick), exe);
      room::drawMusicRoom(machine, painter);
      if (painter.error.empty() && !painter.expected.empty()) painter.error = "the oracle drew more: " + hex(painter.expected.front().address) + " at " + hex(painter.expected.front().site);
      if (!painter.error.empty()) {
        std::printf("%s%s\n", at.c_str(), painter.error.c_str());
        return 1;
      }
      drawCalls += painter.compared;
      textsCompared += painter.texts;
      room::stepAfterDrawing(machine);
      const std::int32_t got = room::stepMusicRoom(machine, pad, tracks, sound);
      if (!sound.error.empty()) {
        std::printf("%s%s\n", at.c_str(), sound.error.c_str());
        return 1;
      }
      if (got != static_cast<std::int32_t>(answer)) {
        std::printf("%sthe answer: the machine %d, the oracle %d\n", at.c_str(), got, static_cast<std::int32_t>(answer));
        return 1;
      }
    }
    if (!sound.expected.empty()) {
      const Expected& left = sound.expected.front();
      std::printf("%sthe oracle %s more (%zu left)\n", at.c_str(), left.draw ? "drew" : ("called " + hex(left.address)).c_str(), sound.expected.size());
      return 1;
    }
    // The stream word has another writer: the demo's fade stops the music (0x2A13A0), which sets it to 0xFF.
    if (outsideStop) machine.streamMode = 0xFF;
    const std::string diff = compare(machine, roomFrom(tick, b, machine.trackPair));
    if (!diff.empty()) {
      std::printf("%s%s\n", at.c_str(), diff.c_str());
      return 1;
    }
  }
  std::printf("menu_music_room_trace %s: %u ticks, %d machine calls (pressed: Circle %d, Start %d, Up/Down %d, Left %d, Right %d), %lld overlay calls (%lld texts' strings), every one agrees\n", name,
              static_cast<unsigned>(ticks.size()), calls, presses[0], presses[1], presses[2], presses[3], presses[4], drawCalls, textsCompared);
  return 0;
}

// The words as the executable's data has them are the machine's first visit (`initialRoom` reads them by address into the struct's order).
int checkInitialWords(const ExeImage& exe) {
  const auto words = room::roomWords(room::initialRoom(exe));
  for (std::size_t i = 0; i < room::kRoomWords; ++i) {
    const std::uint32_t address = room::kRoomFirstAddress + static_cast<std::uint32_t>(4 * i);
    if (exe.u32(address) != words[i]) {
      std::printf("menu_music_room_trace: FAILED, initialRoom's word %s is %s, the executable's %s\n", hex(address).c_str(), hex(words[i]).c_str(), hex(exe.u32(address)).c_str());
      return 1;
    }
  }
  return 0;
}

}  // namespace

int main() {
  const char* folder = std::getenv("KAMATA_MENU_TRACES");
  const std::string exePath = ExeImage::pathFromEnvironment();
  if (!folder || exePath.empty()) {
    std::printf("menu_music_room_trace: SKIPPED, KAMATA_MENU_TRACES or the executable is not set\n");
    return 77;
  }
  ExeImage exe;
  std::string error;
  if (!exe.open(exePath, error)) {
    std::printf("menu_music_room_trace: SKIPPED, %s\n", error.c_str());
    return 77;
  }
  if (checkInitialWords(exe) != 0) return 1;  int skipped = 0, failed = 0;
  struct Span {
    const char* trace;
    std::uint32_t from, to;
  };
  // W3's visit from the set-up to the goodbye's last answer, and a long run of tracks with changes, repeat and the panel.
  for (const Span& s : {Span{"k8-w3-c1", 2257, 4891}, Span{"k8-music-long", 8500, 12500}}) {   // (k8-music-p0 and p1 are older: their header logs no 0x2A0F20)
    const int r = runSpan(folder, s.trace, s.from, s.to, exe);
    if (r == 77) ++skipped;
    else if (r != 0) ++failed;
  }
  if (failed != 0) return 1;
  return skipped == 2 ? 77 : 0;
}
