// V4 for the cinematic's music (register D901; docs/behaviour/cinematic.md 2.1, streams.md 9): the flush words of the music's two voices (46 and 47) in the oracle's batches of the cinematic, read from the stored
// sound trace of r4 (`snd-r4-e`, whose owner skips the cinematic at tick 402) and put beside what the flow's music makes: the levels of `cinematicMusicLevels` (voice 47 the left, voice 46 the right), the stop's key off, no key on
// (the stream voices are keyed by the driver's transfer, `StreamDiscStart` here).
//
//   v4_cinematic_music <sound.kosn> [--show FIRST LAST]     (--show prints the words of the voices 46 and 47 in the ticks, and the flow's calls)
//
// What is pinned: the flow's calls (start `0x2A1118(1, 1)` at tick 364, go `0x2A1360` at 365, stop `0x2A13A0` at 402, twice), the words before the go (both sides 0), the fade-in the oracle's levels make in the three ticks after
// it (6506, 13012, 13013: ramp 2 is raised from 0, not at its level; the flush moves the given level toward its target 0x3FFF by 0x1FFF a tick, 8191, 16382, 16383 times ramp 2's 52,056 / 65,536; Kamata's `FlowMusic` follows it with `sim::followedLevel`: its words equal the oracle's at every tick from 365 to 401), the level from then to the stop
// (13013 on the voice's own side, 0 on the other), the key offs at the stop's tick (402; the driver releases them again at 407). Exit 0 when they agree, 1 when not, 2 on an error, 77 without the trace.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>
#include <string>
#include <variant>
#include <vector>

#include "host/flow_music.h"
#include "host/stream_keys.h"
#include "oracle_import/oracle_sound.h"
#include "oracle_import/oracle_sound_batch.h"
#include "sim/sim_data.h"
#include "v4/sound_batch_events.h"

using namespace kamata;

namespace {

constexpr int kExitSkip = 77;
constexpr std::uint32_t kStartTick = 364, kGoTick = 365, kStopTick = 402;   // the flow's calls in the trace of r4 (observed)
constexpr std::uint32_t kFadeWords[3] = {6506, 13012, 13013};               // the level words of the ticks go + 1 to go + 3 (observed)

int g_failures = 0;
void check(bool ok, const char* what, std::uint32_t tick) {
  if (ok) return;
  ++g_failures;
  std::printf("FAIL tick %u: %s\n", tick, what);
}

struct Words {
  std::int32_t left46 = -1, right46 = -1, left47 = -1, right47 = -1;   // -1: no word in the tick
  bool key46On = false, key47On = false, key46Off = false, key47Off = false;
};

bool read(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

void setWord(std::int32_t& word, bool present, std::int16_t value) {
  if (present) word = value;
}

// The words of voices 46 and 47 in a tick's batch (the last word of a side wins, as the flush's last record does).
bool wordsOf(const oracle_import::OracleSoundTick& tick, std::uint32_t at, Words& out, std::uint32_t& flowCalls, bool show) {
  for (const auto& record : tick.records) {
    if (const auto* entry = std::get_if<oracle_import::OracleSoundEntryArguments>(&record);
        entry != nullptr && entry->function >= 0x2A1118 && entry->function < 0x2A13D0 && (entry->returnAddress < 0x2A1118 || entry->returnAddress >= 0x2A13D0)) {
      if (show) std::printf("tick %u: flow call %x args %x %x\n", at, entry->function, entry->arguments[0], entry->arguments[1]);
      if ((entry->function == 0x2A1118 && at == kStartTick) || (entry->function == 0x2A1360 && at == kGoTick) || (entry->function == 0x2A13A0 && at == kStopTick)) ++flowCalls;
    }
    const auto* call = std::get_if<oracle_import::OracleSoundCall>(&record);
    if (call == nullptr || call->function != oracle_import::kSoundBatchCall) continue;
    const auto batch = v4::translateSoundBatchBytes(call->sent, v4::sampleKeptAsAddress);
    if (!batch.ok()) {
      std::printf("ERROR tick %u: %s\n", at, batch.error.c_str());
      return false;
    }
    for (const sim::SoundEvent& event : batch.value.events) {
      if (const auto* change = std::get_if<sim::VoiceChange>(&event); change != nullptr && (change->voice == 46 || change->voice == 47)) {
        if (show) std::printf("tick %u: %s\n", at, v4::describe(event).c_str());
        const bool is46 = change->voice == 46;
        setWord(is46 ? out.left46 : out.left47, change->fields.left, change->left);
        setWord(is46 ? out.right46 : out.right47, change->fields.right, change->right);
      } else if (const auto* key = std::get_if<sim::VoiceKey>(&event); key != nullptr && (key->voice == 46 || key->voice == 47)) {
        if (show) std::printf("tick %u: %s\n", at, v4::describe(event).c_str());
        bool& flag = key->voice == 46 ? (key->on ? out.key46On : out.key46Off) : (key->on ? out.key47On : out.key47Off);
        flag = true;
      }
    }
  }
  return true;
}

// What the flow's music gives the two voices, tick by tick: the screen's calls at the oracle's ticks (Prepare at the start call's tick, Start at the go's, Stop at the stop's), one `step` for each tick. `left47[t]` and `right46[t]`
// are the words the voices hold after the step of tick `t`, which are the oracle's flush words of tick `t + 1` (the flush at the start of a tick sends what the tree of the one before left).
struct KamataWords {
  std::vector<std::int32_t> left47, right46;
};

KamataWords kamataWords(const host::MusicLevels& levels, std::uint32_t last) {
  host::SoundAssets assets;
  assets.streams.add(host::streamKeyOfEntry(host::kCinematicMusicEntry), std::vector<std::uint8_t>(40 * 0x200, 0));
  host::FlowMusic music(std::move(assets), levels);
  KamataWords out;
  std::int32_t left = 0, right = 0;
  std::size_t seen = 0;
  for (std::uint32_t t = 0; t <= last; ++t) {
    if (t == kStartTick) music.cue(host::MusicCue::Prepare);
    if (t == kGoTick) music.cue(host::MusicCue::Start);
    if (t == kStopTick) music.cue(host::MusicCue::Stop);
    music.step();
    for (; seen < music.levelWords().size(); ++seen) {
      const host::MusicLevelWord& word = music.levelWords()[seen];
      (word.voice == 47 ? left : right) = word.level;
    }
    out.left47.push_back(left);
    out.right46.push_back(right);
  }
  return out;
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::uint8_t> file;
  if (argc < 2 || !read(argv[1], file)) {
    std::printf("SKIP: no sound trace\n");
    return kExitSkip;
  }
  const auto parsed = oracle_import::parseOracleSoundTrace(file);
  if (!parsed.ok()) {
    std::printf("ERROR: %s\n", parsed.error.c_str());
    return 2;
  }
  const auto& ticks = parsed.value.ticks;
  const bool show = argc >= 5 && std::strcmp(argv[2], "--show") == 0;
  const std::uint32_t first = show ? static_cast<std::uint32_t>(std::strtoul(argv[3], nullptr, 10)) : kStartTick - 4;
  const std::uint32_t last = show ? static_cast<std::uint32_t>(std::strtoul(argv[4], nullptr, 10)) : kStopTick + 6;
  if (last >= ticks.size()) {
    std::printf("SKIP: the trace has %zu ticks, the cinematic's are around %u\n", ticks.size(), kStopTick);
    return kExitSkip;
  }

  // What the flow's music makes at the oracle's options (the default step: ramp 2 at 52,056, the level word 0xFFFF, stereo).
  sim::SoundData data;
  data.streamOptions.trackLevels[0] = 0xFFFF;
  data.rampLevels.table[2][0] = 52056;
  data.rampLevels.selector[2] = 0;
  data.stereo = 1;
  const host::MusicLevels kamata = host::cinematicMusicLevels(data);

  const KamataWords own = kamataWords(kamata, last);
  std::uint32_t flowCalls = 0, keyOffs = 0;
  for (std::uint32_t t = first; t <= last; ++t) {
    Words w;
    if (!wordsOf(ticks[t], t, w, flowCalls, show)) return 2;
    if (show) continue;
    if (w.key46On || w.key47On) check(false, "a key on for the music's voices (the driver's transfer keys them)", t);
    if (t >= kStopTick) {
      if (w.key46Off && w.key47Off) {
        check(t == kStopTick || t == kStopTick + 5, "the key offs are in the stop's tick or the one 5 later", t);
        ++keyOffs;
      }
      continue;
    }
    if (w.key46Off || w.key47Off) check(false, "a key off before the stop", t);
    if (t < kStartTick - 1) continue;   // before the set-up's words: not the music's
    if (w.left46 != 0 || w.right47 != 0) check(false, "the other side of a voice is not 0 (voice 47 is the left, voice 46 the right)", t);
    std::int32_t want = 0;
    if (t > kGoTick) want = t < kGoTick + 1 + 3 ? static_cast<std::int32_t>(kFadeWords[t - kGoTick - 1]) : kamata.left;
    if (t >= kGoTick + 1 + 3 && want != kamata.right) check(false, "Kamata's two sides differ", t);
    if (w.left47 != want) check(false, "voice 47's left word", t);
    if (w.right46 != want) check(false, "voice 46's right word", t);
    if (own.left47[t - 1] != w.left47 || own.right46[t - 1] != w.right46) check(false, "Kamata's music word differs from the oracle's flush word", t);
  }
  if (show) return 0;
  check(flowCalls == 4, "the flow's calls (start, go, stop twice) are not at the ticks the test reads", 0);
  check(keyOffs == 2, "the key offs at the stop's tick and 5 ticks later", kStopTick);
  check(kamata.left == 13013 && kamata.right == 13013, "Kamata's level is not the oracle's word", 0);
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("v4_cinematic_music: voices 46 and 47 over ticks %u to %u: start %u, go %u, stop %u; words 0, %u, %u, then %u (Kamata %d); key offs at %u and %u; no key on\n", first, last, kStartTick, kGoTick,
              kStopTick, kFadeWords[0], kFadeWords[1], kFadeWords[2], kamata.left, kStopTick, kStopTick + 5);
  return 0;
}
