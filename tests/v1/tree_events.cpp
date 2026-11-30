// The float events of the calls of an oracle tree recording (docs/formats/ORACLE_TREE.md 4): for each call (exit record) the tick counter of its entry and its events, one line
// each: the rule (the oracle's `Rule` enumeration), the site (an offset in the oracle's image: resolve it with that run's linker map, `tools/study/k6/site_of.py`) and the lanes that differed.
// Used to find out which rule event makes a value (BASELINES "K6 M1": the one-ulp velocity ticks).
//
//   v1_tree_events <tree.kotr> [--tick T]
//   exit 0, 2 an error, 77 no file
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "oracle_import/oracle_tree.h"

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: v1_tree_events <tree.kotr> [--tick T]\n");
    return 2;
  }
  long only = -1;
  for (int i = 2; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--tick") == 0) only = std::strtol(argv[++i], nullptr, 10);
  std::ifstream in(argv[1], std::ios::binary);
  if (!in) {
    std::printf("SKIP: no file %s\n", argv[1]);
    return 77;
  }
  const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  auto opened = kamata::oracle_import::TreeReader::open(bytes);
  if (!opened.ok()) {
    std::printf("ERROR: %s\n", opened.error.c_str());
    return 2;
  }
  kamata::oracle_import::TreeReader reader = std::move(opened.value);
  kamata::oracle_import::TreeRecord record;
  std::uint32_t counter = 0;
  while (reader.next(record)) {
    if (record.kind == kamata::oracle_import::TreeRecordKind::Entry) {
      counter = record.counter;
      continue;
    }
    if (only >= 0 && static_cast<long>(counter) != only) continue;
    std::printf("call at tick %u: %zu events\n", counter, record.events.size());
    for (const auto& e : record.events) std::printf("  rule %u site 0x%llX lanes %u\n", e.rule, static_cast<unsigned long long>(e.site), e.lanes);
  }
  if (!reader.ok()) {
    std::printf("ERROR: %s\n", reader.error().c_str());
    return 2;
  }
  return 0;
}
