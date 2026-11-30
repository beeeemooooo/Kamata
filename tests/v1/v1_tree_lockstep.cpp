// V1 per-tick lockstep over the update tree (plan 7.3): for each call of func_2045E8 in an oracle snapshot file
// (docs/formats/ORACLE_TREE.md), the machine is set to the entry snapshot, the tree is run, and RAM and scratchpad are
// compared with the exit snapshot. The tree is whatever the build linked: the generated functions alone (the layer
// check: they must reproduce the oracle exactly) or generated functions with ports substituted (the port check).
//
//   v1_tree_lockstep <tree.kotr> [--ticks N] [--coverage out.tsv]
//   [--residual in.txt] [--write-residual out.txt] [--allowance N --allowance-rules a,b] [--allowance-denormal M] [--sequence out.txt] [--trace-accesses out.txt]
//   exit 0 equal, 1 a difference, 2 error, 77 no snapshot file; --coverage lists the functions entered, --sequence the entry order
//   of the first call, --write-residual the differences from the oracle that a run of the generated tree shows, --residual those
//   the run must show exactly, --allowance bytes more that may differ in a call with one of the listed oracle rule events
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "access_trace.h"
#include "denormal_count.h"
#include "uncompared_scratch.h"
#include "image_compare.h"
#include "oracle_import/oracle_tree.h"
#include "ps2_log.h"
#include "tree_machine.h"
#include "v0_provenance.h"

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;

constexpr int kExitSkip = 77;

bool readFile(const char* path, std::vector<std::uint8_t>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

void printRuns(const char* what, const kamata::v1::ImageDiff& diff, std::span<const std::uint8_t> ours,
               std::span<const std::uint8_t> theirs) {
  std::printf("    %s: %zu bytes differ in %zu runs\n", what, diff.differing_bytes, diff.run_count);
  for (std::size_t i = 0; i < diff.runs.size() && i < 8; ++i) {
    const auto& run = diff.runs[i];
    std::printf("      0x%08x +%u:", run.offset, run.length);
    for (std::uint32_t b = 0; b < run.length && b < 8; ++b)
      std::printf(" %02x/%02x", ours[run.offset + b], theirs[run.offset + b]);
    std::printf("   (ours/oracle)\n");
  }
}

// Which functions the generated code entered, and in how many of the calls of the tree: the V1 coverage of the ledger.
class Coverage {
 public:
  static void note(const char* name) {
    Coverage& c = instance();
    c.entered_[name] += 1;
    if (!c.first_call_done_) c.first_call_sequence_.push_back(name);
  }
  static void install() { kamata::v0::g_function_entry_hook = &Coverage::note; }

  // Called after each run of the tree: folds that run's entries into the totals.
  static void endCall() {
    Coverage& c = instance();
    for (const auto& [name, count] : c.entered_) {
      c.calls_[name] += count;
      c.ticks_[name] += 1;
    }
    c.entered_.clear();
    c.first_call_done_ = true;
  }

  // The functions entered by the first call of the tree, in order (the control trail of that call).
  static void writeSequence(const char* path) {
    std::ofstream out(path);
    for (const std::string& name : instance().first_call_sequence_) out << name.substr(name.find("_0x") + 3) << char(10);
  }

  static void write(const char* path) {
    std::ofstream out(path);
    out << "address\tentries\tcalls_of_tree_with_entry\n";
    for (const auto& [name, count] : instance().calls_)
      out << name.substr(name.find("_0x") + 3) << '\t' << count << '\t' << instance().ticks_[name] << '\n';
  }

 private:
  static Coverage& instance() {
    static Coverage c;
    return c;
  }
  std::map<std::string, std::uint64_t> entered_, calls_, ticks_;
  std::vector<std::string> first_call_sequence_;
  bool first_call_done_ = false;
};

// The bytes that differ between our run and the oracle's exit state, one text line each ("R" RAM or "S" scratchpad, offset,
// our byte, the oracle's byte), in address order. More than kMaxRuns runs of differences are not listed: the call then
// reports a line that no residual file contains.
std::vector<std::string> mismatchLines(const kamata::v1::ImageDiff& ram, const kamata::v1::ImageDiff& spr,
                                       std::span<const std::uint8_t> ours_ram, std::span<const std::uint8_t> theirs_ram,
                                       std::span<const std::uint8_t> ours_spr, std::span<const std::uint8_t> theirs_spr,
                                       std::uint32_t stack_pointer, std::size_t* dead_stack_bytes) {
  std::vector<std::string> lines;
  // Dead stack: the 64 KiB below the stack pointer the call was entered with. The functions it called leave their frames there;
  // nothing reads them after the call.
  constexpr std::uint32_t kDeadStackBytes = 0x10000;
  const auto dead = [stack_pointer](char region, std::uint32_t offset) {
    return region == 'R' && offset < stack_pointer && offset >= stack_pointer - kDeadStackBytes;
  };
  const auto add = [&lines, &dead, dead_stack_bytes](char region, const kamata::v1::ImageDiff& diff, std::span<const std::uint8_t> ours,
                            std::span<const std::uint8_t> theirs) {
    if (diff.run_count > diff.runs.size()) lines.push_back(std::string(1, region) + " more runs than listed: " + std::to_string(diff.run_count));
    for (const auto& run : diff.runs)
      for (std::uint32_t i = run.offset; i < run.offset + run.length; ++i) {
        char text[48];
        std::snprintf(text, sizeof text, "%c %08x %02x %02x", region, i, ours[i], theirs[i]);
        if (ours[i] == theirs[i]) continue;
        if (dead(region, i))
          ++*dead_stack_bytes;
        else
          lines.push_back(text);
      }
  };
  add('R', ram, ours_ram, theirs_ram);
  add('S', spr, ours_spr, theirs_spr);
  return lines;
}

// The mismatches of a run of the generated tree alone are the oracle's writes that do not come from the tree (other guest
// threads and the dispatcher between the segments of one call). A residual file stores them per call; a run with ports must
// show exactly the same ones. Format: "<call> <region> <offset> <ours> <oracle>" per line.
using Residual = std::map<unsigned, std::vector<std::string>>;

bool readResidual(const char* path, Residual& out) {
  std::ifstream in(path);
  if (!in) return false;
  std::string line;
  while (std::getline(in, line)) {
    const std::size_t space = line.find(' ');
    if (space == std::string::npos) continue;
    out[static_cast<unsigned>(std::strtoul(line.c_str(), nullptr, 10))].push_back(line.substr(space + 1));
  }
  return true;
}

// How many lines are in one list and not in the other.
std::size_t differenceSize(const std::vector<std::string>& a, const std::vector<std::string>& b) {
  const std::set<std::string> in_a(a.begin(), a.end()), in_b(b.begin(), b.end());
  std::size_t count = 0;
  for (const std::string& line : in_a) count += in_b.count(line) == 0;
  for (const std::string& line : in_b) count += in_a.count(line) == 0;
  return count;
}

// The oracle's rule numbers (docs/formats/ORACLE_TREE.md section 4) as a comma list.
std::set<std::uint32_t> parseRules(const char* text) {
  std::set<std::uint32_t> rules;
  for (const char* p = text; *p;) {
    char* end = nullptr;
    rules.insert(static_cast<std::uint32_t>(std::strtoul(p, &end, 10)));
    p = *end == ',' ? end + 1 : end;
    if (end == p && *p) break;
  }
  return rules;
}

bool hasRuleEvent(const std::vector<kamata::oracle_import::TreeEvent>& events, const std::set<std::uint32_t>& rules) {
  return std::any_of(events.begin(), events.end(), [&rules](const auto& e) { return rules.count(e.rule) != 0; });
}
struct Totals {
  unsigned ticks = 0, exact = 0, differing = 0, with_violations = 0, with_events = 0;
  unsigned explained_by_residual = 0, within_allowance = 0;
  std::size_t dead_stack_bytes = 0;  // bytes that differ below the entry stack pointer and are not compared
  long first_difference_tick = -1;
};

}  // namespace

int main(int argc, char** argv) {
  std::printf("%s", kamata::v0::kProvenance);
  std::fflush(stdout);
  if (argc < 2) {
    std::printf("usage: v1_tree_lockstep <tree.kotr> [--ticks N]\n");
    return 2;
  }
  unsigned max_ticks = ~0u;
  const char* coverage_path = nullptr;
  const char* sequence_path = nullptr;
  const char* access_path = nullptr;  // --trace-accesses: the memory the ported functions touch (access_trace.h)
  const char* residual_in_path = nullptr;
  const char* residual_out_path = nullptr;
  std::size_t allowance = 0;  // bytes that may differ from the residual in a call where the oracle recorded one of the rules
  std::size_t denormal_allowance = 0;  // the same where, besides, a ported function wrote a denormal (tests/v1/denormal_count.h)
  std::set<std::uint32_t> allowance_rules;
  for (int i = 2; i + 1 < argc; i += 2)
    if (std::strcmp(argv[i], "--ticks") == 0) max_ticks = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
    else if (std::strcmp(argv[i], "--coverage") == 0) coverage_path = argv[i + 1];
    else if (std::strcmp(argv[i], "--sequence") == 0) sequence_path = argv[i + 1];
    else if (std::strcmp(argv[i], "--trace-accesses") == 0) access_path = argv[i + 1];
    else if (std::strcmp(argv[i], "--residual") == 0) residual_in_path = argv[i + 1];
    else if (std::strcmp(argv[i], "--write-residual") == 0) residual_out_path = argv[i + 1];
    else if (std::strcmp(argv[i], "--allowance") == 0) allowance = std::strtoul(argv[i + 1], nullptr, 10);
    else if (std::strcmp(argv[i], "--allowance-rules") == 0) allowance_rules = parseRules(argv[i + 1]);
    else if (std::strcmp(argv[i], "--allowance-denormal") == 0) denormal_allowance = std::strtoul(argv[i + 1], nullptr, 10);

  std::unordered_map<std::uint64_t, std::uint64_t> accesses;
  if (access_path) kamata::v1::g_accessTrace = &accesses;
  Residual residual_in;
  if (residual_in_path && !readResidual(residual_in_path, residual_in)) {
    std::printf("ERROR: cannot read %s\n", residual_in_path);
    return 2;
  }
  std::optional<std::ofstream> residual_out_file;
  if (residual_out_path) residual_out_file.emplace(residual_out_path);
  std::ofstream* residual_out = residual_out_file ? &*residual_out_file : nullptr;

  std::vector<std::uint8_t> file;
  if (!readFile(argv[1], file)) {
    std::printf("SKIP: no snapshot file at %s\n", argv[1]);
    return kExitSkip;
  }
  auto opened = TreeReader::open(file);
  if (!opened.ok()) {
    std::printf("ERROR: %s\n", opened.error.c_str());
    return 2;
  }
  TreeReader reader = std::move(opened.value);
  kamata::v1::TreeMachine machine;
  Coverage::install();

  Totals totals;
  std::map<std::uint32_t, unsigned> return_pcs;  // how the calls of the root ended
  TreeRecord record;
  bool have_run = false;
  std::uint64_t denormal_before = 0;
  bool denormal_in_call = false;
  while (totals.ticks < max_ticks && reader.next(record)) {
    if (record.kind == TreeRecordKind::Entry) {
      const char* why = nullptr;
      if (!machine.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
        std::printf("ERROR: %s\n", why);
        return 2;
      }
      denormal_before = kamata::v1::g_denormalOutputs;
      machine.runTree();
      denormal_in_call = kamata::v1::g_denormalOutputs != denormal_before;
      ++return_pcs[machine.returnPc()];
      Coverage::endCall();
      have_run = true;
      continue;
    }
    if (!have_run) {
      std::printf("ERROR: an exit record without an entry\n");
      return 2;
    }
    have_run = false;
    ++totals.ticks;
    const auto ram = kamata::v1::compareImages(machine.ram(), reader.ram());
    if (!kamata::v1::adoptUncomparedWords(machine.mutableScratchpad(), reader.scratchpad())) {  // the work record is not compared at the exit (uncompared_scratch.h)
      std::printf("ERROR: a scratchpad image shorter than the work record\n");
      return 2;
    }
    const auto spr = kamata::v1::compareImages(machine.scratchpad(), reader.scratchpad());
    const bool violated = machine.violations().count != 0;
    if (!record.events.empty()) ++totals.with_events;
    if (violated) ++totals.with_violations;
    const unsigned call = totals.ticks - 1;
    const auto observed = mismatchLines(ram, spr, machine.ram(), reader.ram(), machine.scratchpad(), reader.scratchpad(),
                                      machine.entryStackPointer(), &totals.dead_stack_bytes);
    if (residual_out) for (const std::string& line : observed) *residual_out << call << ' ' << line << '\n';
    const std::vector<std::string> none;
    const auto expected = residual_in.find(call);
    const bool matches = observed == (expected == residual_in.end() ? none : expected->second);
    const std::vector<std::string>& wanted = expected == residual_in.end() ? none : expected->second;
    // Plain float differs from the original's rule only where the oracle recorded a rule event in the call (behaviour/arithmetic 6.7):
    // a few bytes may differ there. Counted apart; the bound (13 bytes were measured) is passed by the caller.
    const bool denormal_case = denormal_in_call;  // the denormal is the evidence: the original flushes it (arithmetic 3.7)
    if (!matches && !violated && (hasRuleEvent(record.events, allowance_rules) || denormal_case) &&
        differenceSize(observed, wanted) <= (denormal_case ? std::max(allowance, denormal_allowance) : allowance)) {
      ++totals.within_allowance;
      continue;
    }
    if (matches && !violated) {
      ++totals.exact;
      if (!observed.empty()) ++totals.explained_by_residual;
      continue;
    }
    ++totals.differing;
    if (totals.first_difference_tick < 0) totals.first_difference_tick = record.tick;
    if (totals.differing <= 3) {
      std::set<std::uint32_t> rules;
      for (const auto& e : record.events) rules.insert(e.rule);
      std::printf("tick %u: %zu rule events in the oracle's call (rules:", record.tick, record.events.size());
      for (const std::uint32_t rule : rules) std::printf(" %u", rule);
      std::printf("); %zu bytes beyond the residual; a ported function %s\n", differenceSize(observed, wanted),
                  denormal_in_call ? "wrote a denormal" : "wrote no denormal");
      if (violated)
        std::printf("    %u violation(s) in our run; the first: %s at 0x%08x\n", machine.violations().count,
                    machine.violations().first_what, machine.violations().first_address);
      if (ram.differing_bytes) printRuns("RAM", ram, machine.ram(), reader.ram());
      if (spr.differing_bytes) printRuns("scratchpad", spr, machine.scratchpad(), reader.scratchpad());
    }
  }
  if (!reader.ok()) {
    std::printf("ERROR: %s\n", reader.error().c_str());
    return 2;
  }
  for (const std::uint32_t address : machine.unregisteredLookups())
    std::printf("computed call to 0x%06x, which is not in the ledger\n", address);
  for (const auto& [pc, count] : return_pcs) std::printf("root returned with pc 0x%06x in %u calls\n", pc, count);
  std::printf("%u calls: %u exact (%u of them with the residual of the generated tree), %u within the allowance, %u differ, %u with violations; %u had "
              "rule events in the oracle's call; %zu bytes of dead stack differ and are ignored",
              totals.ticks, totals.exact, totals.explained_by_residual, totals.within_allowance, totals.differing, totals.with_violations,
              totals.with_events, totals.dead_stack_bytes);
  if (totals.first_difference_tick >= 0) std::printf("; first difference at tick %ld", totals.first_difference_tick);
  std::printf("\n");
  if (coverage_path) Coverage::write(coverage_path);
  if (access_path) {
    std::ofstream out(access_path);
    for (const auto& [key, count] : std::map<std::uint64_t, std::uint64_t>(accesses.begin(), accesses.end()))  // sorted: the file is the same every run
      out << std::hex << (key & 0xFFFFFFFFu) << std::dec << ' ' << ((key >> 32) & 0xFF) << ' ' << ((key >> 40) & 1) << ' ' << count << ' ' << std::hex << ((key >> 41) & 0x3FFFFFu) << std::dec << "\n";
  }
  if (sequence_path) Coverage::writeSequence(sequence_path);
  return totals.differing == 0 && totals.ticks > 0 ? 0 : 1;
}
