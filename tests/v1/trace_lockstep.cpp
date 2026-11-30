// V1 from the oracle's state, tick by tick (K6 M0, docs/research/k6-modes.md 7, docs/K6_PLAN.md 2): for every tick of a full-state tick trace, `SimState` is loaded from the
// oracle's memory image at the end of tick t (the base image of a tree recording's first call, with the trace's ranges laid over it), ONE race tick runs over it with the pads the
// oracle's pad records hold at tick t + 1, and the result is compared with the state loaded at the end of tick t + 1. Each tick starts from the oracle's state again, so a
// difference does not spread, a refusal stops one tick only, and the first difference of every field is a first divergence in the strict sense (unlike `v1_trace_compare`, which
// runs Kamata's own state free from a replay file and needs the first tick to be the same).
//
// Compared: the fields `v1_trace_compare` compares (trace_fields.h: the cars, the race record, the data section's words, the intro clock and the pad records, those whose bytes
// lie in the trace's ranges). The allowance is the measured one (arithmetic.md 6.7, gate_lockstep.cpp): a tick is exact, or within the allowance when every differing field is a
// float and at most --max-bytes bytes differ (13), or beyond. A tick whose only differences are a denormal the plain float keeps where the PS2's unit flushes it to zero
// (`Difference::flush`, arithmetic.md 3.6, 3.7, 6.12) is the class "flush"; one whose only differences are zeros, denormals and values below 1e-30 of which some are not a flush (cause not established,
// arithmetic.md 6.12, D1084) is the class "tiny"; neither is an exact tick. A tick the sim refuses (`SimFault`) or whose state does not load is reported by its tick and reason.
//
// THE ALLOWANCE IS NOT arithmetic.md 6.11's. That one admits a call only when the oracle recorded a COP1 event of a table row in it; a tick trace holds no events, so this tool cannot check
// that condition per tick. Here "within" means: every differing field is a float and at most 13 bytes differ, nothing more. The event condition is made per recording instead, from the
// float census of the recording (`floats.tsv` beside it: which function sites fired and how often, BASELINES "K6 M0"), by the person who reads the table: a recording whose census holds a
// site outside the rows of section 3 has an "unexplained" row in BASELINES.
// The report names the compared fields that lie OUTSIDE the trace's ranges: those keep the base image's value at every tick (they are not refreshed) and must not matter, or
// the ranges file is widened for the next recording. The fields of the records that have no address mapping here (sound, particles, scratch work) are not compared.
//
//   v1_trace_lockstep <ticks.kotk> <tree.kotr> [--from T] [--to T] [--show K] [--max-bytes N] [--pads before|same|next] [--data disc|image] [--frame-offset D] [--keep-stream] [--tsv out.tsv] [--autodrive] [--replay]
//                     [--expect <expectations file> --name <recording>]
//   exit 0 when every compared tick is exact, flush, tiny or within the allowance and none was refused, 1 otherwise, 2 an error, 77 no file.
//   With --expect the exit is 0 only when the run equals the recording's line in the file (tests/v1/trace_lockstep_expected.txt: counts, the first refused tick with its reason and the exact list of the beyond ticks with
//   the reason that explains each), so a recording that has a beyond tick is a passing test and a tick that is beyond and not listed, or listed and not beyond, fails it.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "disc_race_data.h"
#include "pad_samples.h"
#include "read_file.h"
#include "sim/race_run.h"
#include "sim/race_flow_stage.h"
#include "sim/replay_step.h"
#include "sim_data_load.h"
#include "sim_image.h"
#include "trace_fields.h"
#include "trace_image.h"

namespace {

namespace sim = kamata::sim;
namespace v1 = kamata::v1;
using kamata::v1::trace::Difference;

// The record's number dropped from a field name ("car 3 x" and "car 5 x" are the one field).
std::string keyOf(const std::string& where) {
  std::string key;
  for (std::size_t at = 0; at < where.size();) {
    const std::size_t end = where.find(' ', at);
    const std::string word = where.substr(at, end == std::string::npos ? std::string::npos : end - at);
    if (word.find_first_not_of("0123456789") != std::string::npos) key += (key.empty() ? "" : " ") + word;
    at = end == std::string::npos ? where.size() : end + 1;
  }
  return key;
}

// The start signal's words (start_signal.h: 0x334AB0 to 0x334AD0, the counter 0x334AC0 among them) from the image, when a range of the trace holds them all.
std::optional<sim::StartSignal> signalOf(const v1::ImageMemory& memory, const std::vector<v1::TraceRange>& ranges) {
  constexpr std::uint32_t kFirst = 0x334AB0, kEnd = 0x334AD4;
  if (std::none_of(ranges.begin(), ranges.end(), [&](const v1::TraceRange& r) { return r.address <= kFirst && kEnd <= r.address + r.length; })) return std::nullopt;
  const auto word = [&](std::uint32_t address) {
    std::int32_t value = 0;
    std::memcpy(&value, memory.ram.data() + address, sizeof value);
    return value;
  };
  sim::StartSignal s;
  s.light = word(0x334AB0);
  s.lastSign = word(0x334AB4);
  s.message = word(0x334AB8);
  s.sign = word(0x334ABC);
  s.redFade = word(0x334AC4);
  s.greenFade = word(0x334AC8);
  s.yellowFade = word(0x334ACC);
  s.blink = word(0x334AD0);
  s.counter = word(0x334AC0);
  return s;
}

std::string signalText(const sim::StartSignal& s) {
  char text[160];
  std::snprintf(text, sizeof text, "light %d last %d message %d sign %d fades %d %d %d blink %d counter %d", s.light, s.lastSign, s.message, s.sign, s.redFade, s.greenFade, s.yellowFade, s.blink, s.counter);
  return text;
}

// The compared fields no range of the trace covers, by record kind and field.
std::vector<std::string> uncoveredFields(const sim::SimState& state, const std::vector<v1::TraceRange>& traceRanges) {
  std::vector<v1::trace::Range> ranges;
  for (const auto& r : traceRanges) ranges.push_back({r.address, r.length});
  std::set<std::string> names;
  v1::walkMappedRecords(state, state, state, [&](const auto&, const auto&, const auto&, const auto& map, const std::string& label, v1::Scope) {
    const bool wanted = label == "race" || label == "words" || label == "intro" || label.rfind("car ", 0) == 0 || label.rfind("pad ", 0) == 0;
    if (!wanted) return;
    for (const v1::FieldEntry& f : map) {
      if (f.kind != v1::FieldClass::State || v1::trace::excluded(label, f.name, false)) continue;
      std::uint32_t address = 0;
      if (!v1::trace::addressOf(label, f, address)) continue;
      if (!v1::trace::covered(ranges, address, f.bytes)) {
        std::string record = label.rfind("car ", 0) == 0 ? "car" : label.rfind("pad ", 0) == 0 ? "pad" : label;
        names.insert(record + " " + (f.group != nullptr ? std::string(f.group) + " " : std::string()) + f.name + " (" + std::to_string(f.bytes) + " bytes at +0x" + [&] {
          char text[16];
          std::snprintf(text, sizeof text, "%X", f.gameOffset);
          return std::string(text);
        }() + ")");
      }
    }
  });
  return {names.begin(), names.end()};
}

// The recording's line of the expectations file: `<name> key=value ...` with the keys ticks, exact, flush, tiny, within, beyond, refused, unloadable, beyond-ticks (`tick:reason,...`, `-` when none)
// and refused-from (`tick:reason`, `-` when none). The reasons come from the lists at the head of the file, in lines `# reasons beyond: id id` and `# reasons refused: id id`: a reason that is
// not in its list fails the recording. Lines starting with # and blank lines are comments.
struct Expectation {
  std::map<std::string, std::string> values;
  std::set<std::string> beyondReasons, refusedReasons;
  bool found = false;
};

std::vector<std::string> wordsOf(const std::string& text, char separator) {
  std::vector<std::string> words;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = text.find(separator, at);
    words.push_back(text.substr(at, end == std::string::npos ? std::string::npos : end - at));
    at = end == std::string::npos ? text.size() : end + 1;
  }
  return words;
}

// Reads the file; false (and a message) when it cannot be opened.
bool readExpectation(const char* path, const std::string& name, Expectation& out, std::string& error) {
  std::FILE* file = std::fopen(path, "r");
  if (!file) {
    error = std::string("the expectations file ") + path + " cannot be opened";
    return false;
  }
  char line[4096];
  while (std::fgets(line, sizeof line, file)) {
    std::string text(line);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    if (text.empty()) continue;
    if (text[0] == '#') {
      for (const auto& [prefix, list] : {std::pair<const char*, std::set<std::string>*>{"# reasons beyond:", &out.beyondReasons}, {"# reasons refused:", &out.refusedReasons}})
        if (text.rfind(prefix, 0) == 0)
          for (const std::string& id : wordsOf(text.substr(std::strlen(prefix)), ' ')) if (!id.empty()) list->insert(id);
      continue;
    }
    const std::vector<std::string> words = wordsOf(text, ' ');
    if (words.empty() || words[0] != name) continue;
    out.found = true;
    for (std::size_t i = 1; i < words.size(); ++i) {
      const std::size_t eq = words[i].find('=');
      if (eq != std::string::npos) out.values[words[i].substr(0, eq)] = words[i].substr(eq + 1);
    }
  }
  std::fclose(file);
  return true;
}

// What a run found, for the check against the expectations.
struct RunCounts {
  std::uint32_t ticks = 0, exact = 0, flush = 0, tiny = 0, within = 0, beyond = 0, refused = 0, unloadable = 0;
  std::vector<std::uint32_t> beyondTicks;
  std::uint32_t refusedFrom = 0;          // the first refused tick, 0 when none
  std::string refusedReason;              // the id of the refusal ("" when none, "mixed" when there is more than one)
};

// The reason id of a refusal's message: the one the recordings hold by design; anything else is not an id and fails.
std::string refusalReasonId(const std::string& message) {
  if (message.find("it has left") != std::string::npos) return "race-left";
  return "unlisted: " + message;
}

// True when the run equals the recording's line: every count, the beyond ticks with a listed reason each, and the first refused tick with its reason.
bool checkExpectation(const char* path, const std::string& name, const RunCounts& run) {
  Expectation expected;
  std::string error;
  if (!readExpectation(path, name, expected, error)) {
    std::printf("EXPECT FAIL: %s\n", error.c_str());
    return false;
  }
  if (!expected.found) {
    std::printf("EXPECT FAIL: no line for %s in %s\n", name.c_str(), path);
    return false;
  }
  bool equal = true;
  const auto number = [&](const char* key, std::uint64_t got) {
    const auto it = expected.values.find(key);
    const std::string want = it == expected.values.end() ? "(missing)" : it->second;
    if (want != std::to_string(got)) {
      std::printf("EXPECT FAIL: %s is %llu, expected %s\n", key, static_cast<unsigned long long>(got), want.c_str());
      equal = false;
    }
  };
  number("ticks", run.ticks);
  number("exact", run.exact);
  number("flush", run.flush);
  number("tiny", run.tiny);
  number("within", run.within);
  number("beyond", run.beyond);
  number("refused", run.refused);
  number("unloadable", run.unloadable);
  std::set<std::uint32_t> listed;   // the beyond ticks the file names, each with a reason from the list
  if (const auto it = expected.values.find("beyond-ticks"); it != expected.values.end() && it->second != "-") {
    for (const std::string& item : wordsOf(it->second, ',')) {
      const std::size_t colon = item.find(':');
      const std::string reason = colon == std::string::npos ? std::string() : item.substr(colon + 1);
      if (!expected.beyondReasons.count(reason)) {
        std::printf("EXPECT FAIL: the beyond tick %s has no reason from the list at the head of the file\n", item.c_str());
        equal = false;
      } else {
        listed.insert(static_cast<std::uint32_t>(std::strtoul(item.substr(0, colon).c_str(), nullptr, 10)));
      }
    }
  }
  for (const std::uint32_t t : run.beyondTicks)
    if (listed.erase(t) == 0) {
      std::printf("EXPECT FAIL: tick %u is beyond the allowance and not listed\n", t);
      equal = false;
    }
  for (const std::uint32_t t : listed) {
    std::printf("EXPECT FAIL: tick %u is listed as beyond and is not\n", t);
    equal = false;
  }
  const auto from = expected.values.find("refused-from");
  const std::string want = from == expected.values.end() ? "(missing)" : from->second;
  std::string got = "-";
  if (run.refused != 0) got = std::to_string(run.refusedFrom) + ":" + run.refusedReason;
  if (want != got) {
    std::printf("EXPECT FAIL: refused-from is %s, expected %s\n", got.c_str(), want.c_str());
    equal = false;
  }
  if (want != "-" && want != "(missing)") {
    const std::size_t colon = want.find(':');
    if (colon == std::string::npos || !expected.refusedReasons.count(want.substr(colon + 1))) {
      std::printf("EXPECT FAIL: the refusal %s has no reason from the list at the head of the file\n", want.c_str());
      equal = false;
    }
  }
  std::printf(equal ? "EXPECT OK: %s\n" : "EXPECT MISMATCH: %s\n", name.c_str());
  return equal;
}

}  // namespace

int main(int argc, char** argv) {
  const char *tracePath = nullptr, *treePath = nullptr, *tsvPath = nullptr, *expectPath = nullptr, *expectName = nullptr;
  std::uint32_t from = 0, to = 0xFFFFFFFFu, maxBytes = 13;
  std::int32_t frameOffset = 0;
  std::size_t show = 8;
  bool useDisc = true;
  bool useReplay = false;   // --replay: the tape and the replay start (K6 M3a); off, the recordings that run into the game's own replay are refused there as before
  bool autodrive = false;   // --autodrive: the recording's player car was driven by the oracle's RRV_ORACLE_AUTODRIVE (k6-oval-auto, k6-trial99-auto)
  int padsFrom = 0;   // -1 the end of the tick before, 0 the end of the tick (the default: 301 of 301 ticks exact on r4), 1 the end of the tick after
  for (int i = 1; i < argc; ++i) {
    const auto more = [&] { return i + 1 < argc; };
    if (std::strcmp(argv[i], "--from") == 0 && more()) from = static_cast<std::uint32_t>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--to") == 0 && more()) to = static_cast<std::uint32_t>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--show") == 0 && more()) show = static_cast<std::size_t>(std::strtoull(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--max-bytes") == 0 && more()) maxBytes = static_cast<std::uint32_t>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--frame-offset") == 0 && more()) frameOffset = static_cast<std::int32_t>(std::strtol(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--pads") == 0 && more()) padsFrom = std::strcmp(argv[i + 1], "before") == 0 ? -1 : std::strcmp(argv[i + 1], "next") == 0 ? 1 : 0, ++i;
    else if (std::strcmp(argv[i], "--data") == 0 && more()) useDisc = std::strcmp(argv[++i], "image") != 0;
    else if (std::strcmp(argv[i], "--keep-stream") == 0) v1::trace::g_keepStream = true;
    else if (std::strcmp(argv[i], "--autodrive") == 0) autodrive = true;
    else if (std::strcmp(argv[i], "--replay") == 0) useReplay = true;
    else if (std::strcmp(argv[i], "--tsv") == 0 && more()) tsvPath = argv[++i];
    else if (std::strcmp(argv[i], "--expect") == 0 && more()) expectPath = argv[++i];
    else if (std::strcmp(argv[i], "--name") == 0 && more()) expectName = argv[++i];
    else if (!tracePath) tracePath = argv[i];
    else treePath = argv[i];
  }
  if (!treePath) {
    std::printf("usage: v1_trace_lockstep <ticks.kotk> <tree.kotr> [--from T] [--to T] [--show K] [--max-bytes N] [--pads before|same|next] [--data disc|image] [--frame-offset D] [--keep-stream] [--tsv out.tsv]\n");
    return 2;
  }
  std::vector<std::uint8_t> traceBytes, treeBytes;
  if (!v1::readFileBytes(tracePath, traceBytes) || !v1::readFileBytes(treePath, treeBytes)) {
    std::printf("SKIP: needs the two files\n");
    return 77;
  }
  auto image = std::make_unique<v1::TraceImage>();
  if (const std::string why = image->open(traceBytes, treeBytes); !why.empty()) {
    std::printf("ERROR: %s\n", why.c_str());
    return 2;
  }
  // The first tick of the update tree starts from a state the base image only half holds (the image is the tree's ENTRY of that tick): the comparison begins at the next one.
  if (from == 0) from = image->baseTick() + 1;
  std::vector<std::string> loaderErrors;
  // The data the tick runs on: Kamata's own loader's from the disc (the data of the run the replay makes: `--data disc`, the default when a disc is named) or the oracle's tables read
  // back from the base image (`--data image`). The two differ where the image holds less than the rules need (a zone or a section gate the loader makes), which is a finding.
  std::unique_ptr<sim::SimData> imageData = v1::loadData(image->memory(), loaderErrors);
  sim::PadSetups setups{};
  // A mode with no specification block (the time attack, free run: the loader reads none) has no table in the image: the image's data is then unusable, and the disc's is needed.
  const bool imageDataOk = loaderErrors.empty() && imageData;
  const std::string imageDataWhy = loaderErrors.empty() ? std::string() : loaderErrors.front();
  image->machine().withCall([&](v1::Call& call) {
    if (imageDataOk) v1::loadTables(call, *imageData);
    setups = v1::setupsOf(call);
  });
  const std::string where = v1::discFromEnvironment();
  std::unique_ptr<v1::DiscGame> disc;
  const sim::SimData* data = imageDataOk ? imageData.get() : nullptr;
  std::optional<kamata::core::Outcome<std::unique_ptr<sim::SimData>>> loaded;
  if (useDisc && !where.empty()) {
    auto opened = v1::DiscGame::open(where);
    if (!opened.ok()) {
      std::printf("ERROR: %s\n", opened.error.c_str());
      return 2;
    }
    disc = std::move(opened.value);
    loaded.emplace(disc->raceData(v1::selectionOf(image->machine().ram())));
    if (!loaded->ok()) {
      std::printf("ERROR: the loader: %s\n", loaded->error.c_str());
      return 2;
    }
    data = loaded->value.get();
  }
  if (data == nullptr) {
    std::printf("ERROR: the base image's data does not load (%s) and no disc is named for the loader's\n", imageDataWhy.c_str());
    return 2;
  }
  std::printf("data: %s\n", data == imageData.get() ? "the base image's tables" : "the loader's, from the disc");

  if (autodrive) (data == imageData.get() ? imageData.get() : loaded->value.get())->testing.autodrive = true;

  struct First {
    std::uint32_t tick = 0, count = 0;
    Difference d;
  };
  std::map<std::string, First> fieldFirst;                                         // beyond-allowance differences, by field
  std::map<std::string, std::pair<std::uint32_t, std::uint32_t>> refusals;         // the reason: first tick, count
  std::map<std::string, std::pair<std::uint32_t, std::uint32_t>> loadFailures;     // the same for a state that does not load
  // Three consecutive ends of tick: tick T runs from the state at the end of T - 1 with the pads of the end of T (measured on r4: 301 of 301 ticks exact; `--pads next` and
  // `before` break the pad records), and is compared with the state at the end of T. The state at T + 1 is only needed for `--pads next`.
  struct Snap {
    std::unique_ptr<sim::SimState> state;
    std::uint32_t tick = 0, treeCalls = 0;
    std::optional<sim::StartSignal> signal;   // the start signal's words, when the trace holds them (the replay's own check below)
  };
  Snap before, current;
  std::uint32_t ticks = 0, exact = 0, within = 0, beyond = 0, refused = 0, flushOnly = 0, tinyOnly = 0, firstBeyond = 0, maxBytesSeen = 0;
  std::vector<std::uint32_t> beyondTicks;
  std::size_t comparedFields = 0;
  std::vector<std::string> uncovered;
  std::vector<v1::trace::Range> ranges;
  for (const auto& x : image->ranges()) ranges.push_back({x.address, x.length});
  std::FILE* tsv = tsvPath ? std::fopen(tsvPath, "w") : nullptr;
  if (tsv) std::fprintf(tsv, "tick\tclass\tfield\tours\ttheirs\n");
  // The game's Replay (K6 M3a): the tape the live ticks record (the race's own tick fills it, `sim::ReplayRun`), and the tick the oracle's input mode becomes 7 in, which is the start of the
  // replay (0x216408: it has no tree call, so no other check would run it). `--replay` turns both on (the recordings of the replay, K6 M3a); without it the finish recordings stay refused where their race has left, as their expectations say.
  sim::ReplayRun replay;
  const auto playbackIn = [](const Snap& snap) { return snap.state->race.inputMode == sim::kInputPlayback; };
  std::uint32_t replayEndedAt = 0, lastPlaybackTick = 0, lastRunTick = 0;   // the tick our replay handler ended in, the last tick the oracle's tree ran in a playback (input mode 7 or 8) and the last tick run
  // The start signal of the replay (0x221528 in 0x216620, replay_step.h): at every tick of the handler the signal is set from the oracle's words at the end of tick t - 1, stepped with the input our
  // handler read (`ReplayRun::signalInput`) and compared with the oracle's at the end of tick t. A run whose handler ticks compared none (the trace lacks the words) fails: the check never drops silently.
  std::uint32_t handlerTicks = 0, signalTicks = 0, signalDiffers = 0, signalFirst = 0;
  std::string signalFirstText;
  const auto runTick = [&](const Snap& next) {
    if (!before.state || !current.state || current.tick < from || current.tick > to) return;
    const bool starts = useReplay && playbackIn(current) && !playbackIn(before);
    if (current.treeCalls == 0 && !starts) return;
    if (current.tick != before.tick + 1 || next.tick != current.tick + 1) return;
    auto ours = std::make_unique<sim::SimState>(*before.state);
    sim::TickInput input;
    if (useReplay) input.replay = &replay;
    input.replayRequested = starts;
    input.pads = v1::samplesOf(padsFrom > 0 ? *next.state : padsFrom == 0 ? *current.state : *before.state);
    input.frameWord = static_cast<std::uint32_t>(static_cast<std::int64_t>(current.tick) + frameOffset);
    sim::Events events;
    const std::uint32_t tick = current.tick;
    const bool wasPlaying = replay.playing;
    lastRunTick = tick;
    if (useReplay && current.treeCalls != 0 && current.state->race.inputMode >= sim::kInputPlayback) lastPlaybackTick = tick;
    ++ticks;
    try {
      sim::stepRaceTick(*ours, *data, setups, input, std::nullopt, events);
      if (wasPlaying && !replay.playing) replayEndedAt = tick;
      if (wasPlaying) ++handlerTicks;
      if (wasPlaying && before.signal && current.signal) {
        sim::StartSignal stepped = *before.signal;
        sim::stepStartSignal(stepped, replay.signalInput);
        ++signalTicks;
        if (stepped != *current.signal && signalDiffers++ == 0) {
          signalFirst = tick;
          signalFirstText = "ours " + signalText(stepped) + "; theirs " + signalText(*current.signal);
        }
      }
      std::vector<Difference> found;
      bool flushSeen = false, tinySeen = false;
      for (Difference& d : v1::trace::differences(*ours, *current.state, ranges, false, comparedFields)) {
        if (d.flush || d.tiny) {
          (d.flush ? flushSeen : tinySeen) = true;
          if (tsv) std::fprintf(tsv, "%u\t%s\t%s\t%s\t%s\n", tick, d.flush ? "flush" : "tiny", d.where.c_str(), d.ours.c_str(), d.theirs.c_str());
        } else {
          found.push_back(std::move(d));
        }
      }
      if (found.empty()) {
        if (tinySeen) ++tinyOnly;
        else if (flushSeen) ++flushOnly;
        else ++exact;
        return;
      }
      std::uint32_t bytes = 0;
      bool onlyFloats = true;
      for (const Difference& d : found) {
        bytes += d.bytes;
        onlyFloats = onlyFloats && d.isFloat;
      }
      maxBytesSeen = std::max(maxBytesSeen, bytes);
      const bool ok = onlyFloats && bytes <= maxBytes;
      if (ok) {
        ++within;
      } else {
        ++beyond;
        beyondTicks.push_back(tick);
        if (firstBeyond == 0) firstBeyond = tick;
      }
      for (const Difference& d : found) {
        if (tsv) std::fprintf(tsv, "%u\t%s\t%s\t%s\t%s\n", tick, ok ? "within" : "beyond", d.where.c_str(), d.ours.c_str(), d.theirs.c_str());
        if (ok) continue;
        First& f = fieldFirst.try_emplace(keyOf(d.where), First{tick, 0, d}).first->second;
        ++f.count;
      }
    } catch (const sim::SimFault& fault) {
      ++refused;
      auto& slot = refusals.try_emplace(fault.what(), std::make_pair(tick, 0u)).first->second;
      ++slot.second;
    }
  };
  while (image->next()) {
    std::vector<std::string> errors;
    Snap next;
    next.state = v1::loadState(image->memory(), errors);
    next.tick = image->tick();
    next.treeCalls = image->treeCalls();
    if (useReplay) next.signal = signalOf(image->memory(), image->ranges());
    if (!errors.empty() || !next.state) {
      const std::string why = errors.empty() ? "no state" : errors.front();
      auto& slot = loadFailures.try_emplace(why, std::make_pair(image->tick(), 0u)).first->second;
      ++slot.second;
      before = Snap{};
      current = Snap{};
      continue;
    }
    if (uncovered.empty()) uncovered = uncoveredFields(*next.state, image->ranges());
    runTick(next);
    before = std::move(current);
    current = std::move(next);
  }
  if (tsv) std::fclose(tsv);
  if (!image->error().empty()) {
    std::printf("ERROR: %s\n", image->error().c_str());
    return 2;
  }
  std::printf("%u ticks from the oracle's state (%zu field comparisons, %zu a tick): %u exact, %u flush only, %u tiny only, %u within the allowance (floats only, at most %u bytes; the most seen %u), %u beyond, %u refused, %zu not loadable",
              ticks, comparedFields, ticks != 0 ? comparedFields / ticks : 0, exact, flushOnly, tinyOnly, within, maxBytes, maxBytesSeen, beyond, refused, loadFailures.size());
  if (beyond != 0) std::printf("; the first beyond is tick %u", firstBeyond);
  std::printf("\n");
  if (!beyondTicks.empty()) {
    std::printf("beyond ticks:");
    for (const std::uint32_t t : beyondTicks) std::printf(" %u", t);
    std::printf("\n");
  }
  for (const auto& [why, at] : refusals) std::printf("  refused at tick %u (%u ticks): %s\n", at.first, at.second, why.c_str());
  for (const auto& [why, at] : loadFailures) std::printf("  state not loadable at tick %u (%u ticks): %s\n", at.first, at.second, why.c_str());
  std::vector<std::pair<std::uint32_t, std::string>> order;
  for (const auto& [key, f] : fieldFirst) order.emplace_back(f.tick, key);
  std::sort(order.begin(), order.end());
  if (!order.empty()) std::printf("%zu fields beyond the allowance in some tick (first tick, count, field, ours, theirs):\n", order.size());
  for (std::size_t i = 0; i < order.size() && i < show; ++i) {
    const First& f = fieldFirst[order[i].second];
    std::printf("  %6u %5u  %-44s ours %s  theirs %s\n", f.tick, f.count, f.d.where.c_str(), f.d.ours.c_str(), f.d.theirs.c_str());
  }
  std::printf("%zu compared fields lie outside the trace's ranges (not refreshed: they keep the base image's value):\n", uncovered.size());
  for (const std::string& name : uncovered) std::printf("  %s\n", name.c_str());
  bool replayEndsApart = false;
  if (useReplay && (replayEndedAt != 0 || lastPlaybackTick != 0)) {
    // The handler's own words (0x1DD253C, 0x1DD2540) are not in the state the trace loads, so the end of the replay is checked here. Where ours ended, the oracle's replay ran its last tick in that tick (its
    // results ticks have no tree call, so a later end of ours would show nowhere else); where ours has not ended, the oracle's replay must be running at the last tick run (a recording stops while the
    // replay of a race that never finishes its laps waits for Start).
    const std::uint32_t expected = replay.playing ? lastRunTick : replayEndedAt;
    replayEndsApart = lastPlaybackTick != expected;
    if (replay.playing) std::printf("replay handler: ours is still playing at the last tick run (%u), the oracle's last playback tick is %u%s\n", lastRunTick, lastPlaybackTick, replayEndsApart ? "  <-- DIFFERENT" : "");
    else std::printf("replay handler: ours ended in tick %u, the oracle's last playback tick is %u%s\n", replayEndedAt, lastPlaybackTick, replayEndsApart ? "  <-- DIFFERENT" : "");
  }
  const bool signalUnchecked = handlerTicks != 0 && signalTicks == 0;
  if (useReplay) {
    std::printf("replay start signal: %u of %u handler ticks compared, %u differ", signalTicks, handlerTicks, signalDiffers);
    if (signalDiffers != 0) std::printf("; the first is tick %u: %s", signalFirst, signalFirstText.c_str());
    if (signalUnchecked) std::printf("  <-- NOT CHECKED: the trace does not hold the words 0x334AB0 to 0x334AD3");
    std::printf("\n");
  }
  if (replayEndsApart || signalDiffers != 0 || signalUnchecked) return 1;
  if (expectPath != nullptr) {
    if (expectName == nullptr) {
      std::printf("ERROR: --expect needs --name\n");
      return 2;
    }
    RunCounts run{ticks, exact, flushOnly, tinyOnly, within, beyond, refused, static_cast<std::uint32_t>(loadFailures.size()), beyondTicks, 0, ""};
    for (const auto& [why, at] : refusals) {
      if (run.refusedFrom == 0 || at.first < run.refusedFrom) run.refusedFrom = at.first;
      const std::string id = refusalReasonId(why);
      run.refusedReason = run.refusedReason.empty() || run.refusedReason == id ? id : "mixed";
    }
    return checkExpectation(expectPath, expectName, run) ? 0 : 1;
  }
  return beyond == 0 && refused == 0 && loadFailures.empty() ? 0 : 1;
}
