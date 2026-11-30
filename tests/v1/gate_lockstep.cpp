// The K1 gate's whole-race lockstep (docs/PLAN.md section 8, K1 gate; docs/behaviour/arithmetic.md 6.7 and 6.11): every call of the update tree of one or
// more oracle recordings (the chunks of a whole race, in order), run as one tick of the tree over `SimState` from the oracle's entry state, and compared
// with the oracle's state at the exit of the call, field by field and by class (state_compare.h, the work record skipped). Each call is one of:
//   exact;
//   within the allowance: the oracle recorded a COP1 event in the call and every event of the call is of a rule that has a row in the table (arithmetic.md
//   section 3), every field that differs is a float, and at most `--max-bytes` bytes differ in all (13: the measured bound, 6.7);
//   explained by the denormal flush: the same events, but more bytes or a field that is not a float (an integer made from a float), and the call run
//   again from the same entry state with the denormals flushed comes within the allowance with
//   floats only (a difference that the flush does not remove is not explained by it); the count and the largest are reported apart (6.11);
//   beyond: a porting error, reported by its tick and field.
// `sim::step` is the whole tree over the state (every function is bound): no machine runs any function, the machine only holds the image the loaders read.
// An `External` field is compared with the state the tick started from, not the oracle's exit: outside code (the channel functions, the host) may write it during the
// oracle's call, and the tree must leave it as it found it.
//
//   v1_gate_lockstep <tree.kotr>... [--max-bytes N] [--calls N] [--show K] [--log out.tsv] [--ftz]
//   exit 0 when every call is exact, within the allowance or explained by the flush, 1 when one is not, 2 an error, 77 no snapshot
//   --calls (or --ticks): at most N calls in all, counted over the files together (the ctest slice passes one file).
//   --ftz: every call runs with the denormals flushed (diagnosis; its numbers are never the gate's).
#include <xmmintrin.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "oracle_import/oracle_tree.h"
#include "sim_data_load.h"
#include "sim_image.h"
#include "state_compare.h"
#include "state_walk.h"
#include "sim/step.h"
#include "tree_machine.h"

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;

constexpr int kExitSkip = 77;

struct Totals {
  unsigned calls = 0, exact = 0, allowed = 0, flushed = 0, beyond = 0, refused = 0, unknownRule = 0, recordedWords = 0, recordedWrong = 0, restartCalls = 0, driverWrittenCalls = 0;
  unsigned maxAllowedBytes = 0, maxFlushedBytes = 0, maxFlushedRerunBytes = 0;
  long firstBeyondTick = -1;
  std::map<std::string, unsigned> allowedFields, flushedFields, beyondFields;  // the fields that differed, and in how many calls
  std::map<std::string, unsigned> outsideFields;                                // the External fields the oracle's exit has changed from its entry (outside code wrote them)
  std::map<std::uint32_t, unsigned> allowedRules;                              // the rules of the oracle's events in the calls within the allowance
  std::size_t loaderErrors = 0;
};

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

// The oracle's rule numbers (formats/ORACLE_TREE.md section 4): `cop1.add` is 0, then sub, mul, div, sqrt, cvt.w, c.eq, c.lt, c.le; `cop2.add` is 9, then
// sub, mul, div, mulq, max, min, ftoi, vdiv, vsqrt, vrsqrt.
enum Rule : std::uint32_t {
  kCop1Sub = 1, kCop1Mul = 2, kCop1Div = 3, kCompareEq = 6, kCompareLess = 7, kCompareLessEqual = 8,
  kFirstVectorRule = 9, kCop2Sub = 10, kCop2Mul = 11, kCop2Vdiv = 17,
};

// The rules that have a row in the table of arithmetic.md section 3: cop1.sub (3.8), mul (3.2, 3.3, 3.6, 3.7), div (3.1, 3.4), the compares (3.11),
// cop2.sub (3.5), cop2.mul (3.10), cop2.vdiv (3.9). An event of another rule is a site that is not in the table: the call is reported (the plan's stop
// rule asks for a guard and a row).
bool inTable(std::uint32_t rule) {
  return rule == kCop1Sub || rule == kCop1Mul || rule == kCop1Div || rule == kCompareEq || rule == kCompareLess || rule == kCompareLessEqual ||
         rule == kCop2Sub || rule == kCop2Mul || rule == kCop2Vdiv;
}

// The denormals flushed while it lives: the diagnosis of arithmetic.md 6.11, never what Kamata does.
class FlushToZero {
 public:
  explicit FlushToZero(bool on) : saved_(_mm_getcsr()), on_(on) {
    if (on_) _mm_setcsr(saved_ | 0x8040u);
  }
  ~FlushToZero() {
    if (on_) _mm_setcsr(saved_);
  }
  FlushToZero(const FlushToZero&) = delete;
  FlushToZero& operator=(const FlushToZero&) = delete;

 private:
  unsigned saved_;
  bool on_;
};

unsigned bytesOf(const std::vector<kamata::v1::FieldDifference>& differences) {
  unsigned bytes = 0;
  for (const auto& d : differences) bytes += d.differingBytes;
  return bytes;
}

bool allFloats(const std::vector<kamata::v1::FieldDifference>& differences) {
  return std::all_of(differences.begin(), differences.end(), [](const auto& d) { return d.isFloat; });
}

enum class Verdict { Exact, Allowed, Flushed, Beyond };

struct Options {
  unsigned maxBytes = 13, maxCalls = 0xFFFFFFFFu, show = 5;
  bool alwaysFlush = false;
  std::ofstream* log = nullptr;
};

// One recording. Returns 0, or the exit code of an error.
int runFile(const char* path, const Options& options, Totals& totals) {
  std::vector<std::uint8_t> file;
  if (!readFile(path, file)) {
    std::printf("SKIP: no snapshot file at %s\n", path);
    return kExitSkip;
  }
  auto opened = TreeReader::open(file);
  if (!opened.ok()) {
    std::printf("ERROR: %s: %s\n", path, opened.error.c_str());
    return 2;
  }
  TreeReader reader = std::move(opened.value);
  kamata::v1::TreeMachine machine;  // only the image the loaders read: no function runs on it
  std::unique_ptr<kamata::sim::SimState> state, entryState;
  std::unique_ptr<kamata::sim::SimData> data;
  kamata::sim::Events events;
  std::vector<std::string> loaderErrors;
  TreeRecord record;
  bool refused = false, entered = false;
  // One tick of `sim::step` over `from`; true when a function refused.
  const auto tick = [&](kamata::sim::SimState& from, bool flush) {
    FlushToZero mode(flush);
    events.clear();
    try {
      kamata::sim::step(from, *data, events);
    } catch (const kamata::sim::SimFault&) {
      return true;
    }
    return false;
  };
  const unsigned before = totals.calls;
  while (totals.calls < options.maxCalls && reader.next(record)) {
    if (record.kind == TreeRecordKind::Entry) {
      entered = true;
      const char* why = nullptr;
      if (!machine.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
        std::printf("ERROR: %s\n", why);
        return 2;
      }
      state = kamata::v1::loadState({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
      if (!data) {  // the specifications and the tables are those of the race: read once per recording, from its first call
        data = kamata::v1::loadData({machine.mutableRam(), machine.mutableScratchpad()}, loaderErrors);
        machine.withCall([&](kamata::v1::Call& call) { kamata::v1::loadTables(call, *data); });
      }
      entryState = std::make_unique<kamata::sim::SimState>(*state);  // the state the tick starts from: the External fields are compared with it, and the flush control reruns from it
      refused = tick(*state, options.alwaysFlush);
      if (refused && ++totals.refused <= options.show) std::printf("tick %u: a function of the tree refused\n", record.tick);
      continue;
    }
    if (!entered) {
      std::printf("ERROR: %s: an exit record without an entry\n", path);
      return 2;
    }
    entered = false;
    ++totals.calls;
    std::vector<std::uint8_t> ram(reader.ram().begin(), reader.ram().end()), scratchpad(reader.scratchpad().begin(), reader.scratchpad().end());
    const auto expected = kamata::v1::loadState({ram, scratchpad}, loaderErrors);
    auto differences = kamata::v1::compareWholeStates(*state, *expected, *entryState);
    // The streamed slots' callbacks (a page was consumed, a stream is prepared) are the mixer's and run on another thread: one that lands inside the oracle's call changes the slots and the
    // page addresses there. A stream field the tree did not touch (the same as at the entry) but that differs from the exit is that: not the tree's to reproduce (V4 checks the callbacks).
    {
      std::set<std::string> changedByTree;
      for (const auto& d : kamata::v1::compareWholeStates(*state, *entryState)) changedByTree.insert(d.where);
      const std::size_t before = differences.size();
      std::erase_if(differences, [&](const kamata::v1::FieldDifference& d) {
        const bool stream = d.where.rfind("sound stream slot ", 0) == 0 || d.where.rfind("stream ", 0) == 0;
        return stream && changedByTree.count(d.where) == 0;
      });
      totals.driverWrittenCalls += differences.size() != before;
    }
    // The words the pad source stored into a recording buffer (an event, not state): each must be the halfword the oracle's buffer holds at that frame.
    unsigned recordedWrong = 0;
    for (const auto& r : events.recordedPads) {
      const std::uint32_t at = kamata::v1::image_detail::readWord({ram, scratchpad}, kamata::v1::recordingBufferWord(r.player)) + 2u * static_cast<std::uint32_t>(r.frame);
      ++totals.recordedWords;
      if (at + 2 > ram.size() || static_cast<std::uint16_t>(ram[at] | (ram[at + 1] << 8)) != r.word) ++recordedWrong;
    }
    totals.recordedWrong += recordedWrong;
    // What outside code wrote during the oracle's call (an External field that differs between the entry and the exit) is not the tree's to reproduce.
    for (const auto& d : kamata::v1::compareAgainst(*entryState, *entryState, *expected, kamata::v1::Scope::Whole)) ++totals.outsideFields[kamata::v1::labelKey(d.where)];
    const bool restarted = std::any_of(events.sound.begin(), events.sound.end(), [](const kamata::sim::SoundEvent& e) { return std::holds_alternative<kamata::sim::StreamClip>(e) || std::holds_alternative<kamata::sim::StreamMemoryClip>(e); });
    totals.restartCalls += restarted;
    std::set<std::uint32_t> rules;
    bool unknown = false, scalar = false;  // a COP1 event: the vector rules fire in every call (rows 3.5 and 3.10) and explain nothing by themselves
    for (const auto& e : record.events) {
      rules.insert(e.rule);
      unknown |= !inTable(e.rule);
      scalar |= e.rule < kFirstVectorRule;
    }
    totals.unknownRule += unknown;
    const unsigned bytes = bytesOf(differences);
    unsigned rerunBytes = 0;
    const bool explicable = !refused && recordedWrong == 0 && scalar && !unknown;
    Verdict verdict = Verdict::Beyond;
    if (refused || recordedWrong != 0) verdict = Verdict::Beyond;
    else if (differences.empty()) verdict = Verdict::Exact;
    else if (explicable && bytes <= options.maxBytes && allFloats(differences)) verdict = Verdict::Allowed;
    else if (explicable && !options.alwaysFlush) {  // more bytes, or an integer: the same call again, from the same state, with the denormals flushed
      auto rerun = std::make_unique<kamata::sim::SimState>(*entryState);
      const bool again = tick(*rerun, true);
      const auto rerunDifferences = kamata::v1::compareWholeStates(*rerun, *expected, *entryState);
      rerunBytes = bytesOf(rerunDifferences);
      if (!again && allFloats(rerunDifferences) && rerunBytes <= options.maxBytes) verdict = Verdict::Flushed;
    }
    std::vector<std::string> fields;
    for (const auto& d : differences) fields.push_back(kamata::v1::labelKey(d.where));
    if (options.log && verdict != Verdict::Exact) {
      static const char* const names[] = {"exact", "allowed", "flushed", "BEYOND"};
      *options.log << record.tick << '\t' << names[static_cast<int>(verdict)] << '\t' << bytes << '\t' << rerunBytes << '\t' << record.events.size() << '\t';
      for (const std::uint32_t r : rules) *options.log << r << ',';
      *options.log << '\t';
      std::set<std::pair<std::uint32_t, std::uint64_t>> eventSites;  // the sites of every event: the linker map names the function
      for (const auto& e : record.events) eventSites.insert({e.rule, e.site});
      for (const auto& [rule, site] : eventSites) *options.log << rule << '@' << std::hex << site << std::dec << ',';
      *options.log << '\t';
      for (const auto& d : differences) *options.log << d.where << ':' << d.differingBytes << ' ';
      *options.log << '\n';
    }
    switch (verdict) {
      case Verdict::Exact: ++totals.exact; continue;
      case Verdict::Allowed:
        ++totals.allowed;
        totals.maxAllowedBytes = std::max(totals.maxAllowedBytes, bytes);
        for (const auto& f : fields) ++totals.allowedFields[f];
        for (const std::uint32_t r : rules) ++totals.allowedRules[r];
        continue;
      case Verdict::Flushed:
        ++totals.flushed;
        totals.maxFlushedBytes = std::max(totals.maxFlushedBytes, bytes);
        totals.maxFlushedRerunBytes = std::max(totals.maxFlushedRerunBytes, rerunBytes);
        for (const auto& f : fields) ++totals.flushedFields[f];
        continue;
      case Verdict::Beyond: break;
    }
    ++totals.beyond;
    if (totals.firstBeyondTick < 0) totals.firstBeyondTick = record.tick;
    for (const auto& f : fields) ++totals.beyondFields[f];
    if (totals.beyond <= options.show) {
      std::printf("tick %u: %u bytes in %zu fields differ from the oracle (%zu rule events%s%s%s%s)\n", record.tick, bytes, differences.size(),
                  record.events.size(), unknown ? ", one of a rule that is not in the table" : "", scalar ? "" : ", none of COP1",
                  refused ? ", the tree refused" : "", recordedWrong ? ", a recorded pad word is wrong" : "");
      for (std::size_t i = 0; i < differences.size() && i < 8; ++i)
        std::printf("    %s: %u bytes%s\n", differences[i].where.c_str(), differences[i].differingBytes, differences[i].isFloat ? "" : " (not a float)");
    }
  }
  if (!reader.ok()) {
    std::printf("ERROR: %s: %s\n", path, reader.error().c_str());
    return 2;
  }
  totals.loaderErrors += loaderErrors.size();
  if (!loaderErrors.empty()) std::printf("first loader error in %s: %s\n", path, loaderErrors.front().c_str());
  std::printf("%s: %u calls\n", path, totals.calls - before);
  return 0;
}

void printCounts(const char* what, const std::map<std::string, unsigned>& counts) {
  if (counts.empty()) return;
  std::printf("%s (calls):", what);
  for (const auto& [field, count] : counts) std::printf(" %s (%u)", field.c_str(), count);
  std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<const char*> files;
  Options options;
  const char* logPath = nullptr;
  for (int i = 1; i < argc; ++i) {
    const auto flag = [&](const char* name) { return std::strcmp(argv[i], name) == 0 && i + 1 < argc; };
    if (flag("--max-bytes")) options.maxBytes = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (flag("--calls") || flag("--ticks")) options.maxCalls = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (flag("--show")) options.show = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
    else if (flag("--log")) logPath = argv[++i];
    else if (std::strcmp(argv[i], "--ftz") == 0) options.alwaysFlush = true;
    else files.push_back(argv[i]);
  }
  if (files.empty()) {
    std::printf("usage: v1_gate_lockstep <tree.kotr>... [--max-bytes N] [--calls N] [--show K] [--log out.tsv] [--ftz]\n");
    return 2;
  }
  std::optional<std::ofstream> logFile;
  if (logPath) logFile.emplace(logPath);
  options.log = logFile ? &*logFile : nullptr;
  Totals totals;
  for (const char* path : files) {
    if (const int rc = runFile(path, options, totals); rc != 0) return rc;
    std::fflush(stdout);
  }
  std::printf("%u calls%s: %u exact, %u within the allowance (at most %u bytes, the most seen %u), %u explained by the denormal flush (the most bytes %u, "
              "%u in the rerun), %u beyond, %u refused by a function, %u with an event of a rule not in the table, %zu loader errors, %u recorded pad words checked (%u wrong), %u calls with a channel restart event, %u with stream fields the mixer's callbacks wrote during the oracle's call (left out)",
              totals.calls, options.alwaysFlush ? " (all with the denormals flushed: diagnosis)" : "", totals.exact, totals.allowed, options.maxBytes,
              totals.maxAllowedBytes, totals.flushed, totals.maxFlushedBytes, totals.maxFlushedRerunBytes, totals.beyond,
              totals.refused, totals.unknownRule, totals.loaderErrors, totals.recordedWords, totals.recordedWrong, totals.restartCalls, totals.driverWrittenCalls);
  if (totals.firstBeyondTick >= 0) std::printf("; first difference beyond the allowance at tick %ld", totals.firstBeyondTick);
  std::printf("\n");
  printCounts("External fields changed by outside code in the oracle's call", totals.outsideFields);
  printCounts("fields within the allowance", totals.allowedFields);
  printCounts("fields explained by the flush", totals.flushedFields);
  printCounts("fields beyond", totals.beyondFields);
  if (!totals.allowedRules.empty()) {
    std::printf("rules of the events in the calls within the allowance (calls):");
    for (const auto& [rule, count] : totals.allowedRules) std::printf(" %u (%u)", rule, count);
    std::printf("\n");
  }
  return totals.beyond == 0 && totals.recordedWrong == 0 && totals.refused == 0 && totals.loaderErrors == 0 && totals.calls > 0 ? 0 : 1;
}
