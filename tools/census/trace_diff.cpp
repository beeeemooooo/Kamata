// trace_diff A.kotk B.kotk PREFIX SHOW [CAP]: compares two oracle tick traces (docs/formats/ORACLE_TRACE.md) on their first
// PREFIX ranges, tick by tick. Prints the differing bytes (address, A, B; at most CAP (40) a tick) of the first SHOW ticks that
// differ, then the number of differing ticks and bytes over the whole trace. Both traces must list the same ranges.
// Environment: TD_FROM and TD_TO bound the ticks printed, TD_SHIFT is the block size's power of two (8: 256 bytes; 2: words).
// The traces are read by `oracle_import::OracleTraceReader`, the one checked reader (D70).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "oracle_import/oracle_trace.h"

namespace {

using namespace kamata::oracle_import;

// One trace, opened and replayed a tick at a time onto the image of its ranges.
struct Replayed {
  std::vector<std::uint8_t> file;
  OracleTraceReader reader;
  OracleRangeImage image{std::vector<OracleRange>{}};
  std::uint64_t ticks = 0;

  bool open(const char* path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
      error = std::string("cannot open ") + path;
      return false;
    }
    file.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    auto opened = OracleTraceReader::open(file);
    if (!opened.ok()) {
      error = std::string(path) + ": " + opened.error;
      return false;
    }
    if (opened.value.dataMode() == 0) {
      error = std::string(path) + ": a hash-only trace has no bytes";
      return false;
    }
    reader = std::move(opened.value);
    image = OracleRangeImage(reader.ranges());
    return true;
  }
  // The next tick onto the image; false at the end, with `error` set when the trace is damaged.
  bool next(std::uint32_t& counter, std::string& error) {
    OracleTick tick;
    const auto more = reader.next(tick, [this](const OracleRun& run) { image.apply(run); });
    if (!more.ok()) {
      error = more.error;
      return false;
    }
    if (!more.value) return false;
    counter = tick.tick;
    ++ticks;
    return true;
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 5 && argc != 6) {
    std::fprintf(stderr, "usage: kamata_trace_diff A B PREFIX SHOW [CAP]\n");
    return 1;
  }
  Replayed a, b;
  std::string error;
  if (!a.open(argv[1], error) || !b.open(argv[2], error)) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
  }
  const std::uint32_t prefix = std::strtoul(argv[3], nullptr, 10), show = std::strtoul(argv[4], nullptr, 10);
  std::uint32_t shown = 0, ca = 0, cb = 0;
  const std::uint64_t from = std::getenv("TD_FROM") ? std::strtoull(std::getenv("TD_FROM"), nullptr, 10) : 0;
  const std::uint64_t to = std::getenv("TD_TO") ? std::strtoull(std::getenv("TD_TO"), nullptr, 10) : ~0ull;
  const std::uint64_t cap = argc > 5 ? std::strtoull(argv[5], nullptr, 10) : 40;
  std::uint64_t diffTicks = 0, diffBytes = 0;
  const unsigned shift = std::getenv("TD_SHIFT") ? std::strtoul(std::getenv("TD_SHIFT"), nullptr, 10) : 8;   // block size 2^shift
  std::map<std::uint32_t, std::uint64_t> pages;
  std::map<std::uint32_t, std::uint64_t> firstTick;
  while (a.next(ca, error) && b.next(cb, error)) {
    std::uint64_t here = 0;
    for (std::uint32_t i = 0; i < prefix && i < a.image.rangeCount() && i < b.image.rangeCount(); ++i) {
      const std::vector<std::uint8_t>& left = a.image.range(i);
      const std::vector<std::uint8_t>& right = b.image.range(i);
      const std::uint32_t address = a.reader.ranges()[i].address;
      for (std::uint32_t k = 0; k < left.size() && k < right.size(); ++k) {
        if (left[k] == right[k]) continue;
        ++here;
        ++pages[(address + k) >> shift];
        firstTick.emplace((address + k) >> shift, a.ticks - 1);
        if (shown < show && here <= cap && a.ticks - 1 >= from && a.ticks - 1 <= to) {
          std::printf("tick %llu counter %u addr %06x A=%02x B=%02x\n", static_cast<unsigned long long>(a.ticks - 1), ca, address + k, left[k], right[k]);
        }
      }
    }
    if (here != 0) {
      ++diffTicks;
      diffBytes += here;
      if (shown < show) ++shown;
    }
  }
  if (!error.empty()) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return 2;
  }
  std::printf("differing ticks %llu, differing bytes %llu\n", static_cast<unsigned long long>(diffTicks), static_cast<unsigned long long>(diffBytes));
  // where the differences are, per block, and how many different bytes were seen there over the whole trace
  for (const auto& p : pages) {
    std::printf("block %06x-%06x: %llu differing bytes over all ticks, first at tick %llu\n", p.first << shift, (p.first << shift) + (1u << shift) - 1, static_cast<unsigned long long>(p.second),
                static_cast<unsigned long long>(firstTick[p.first]));
  }
  return 0;
}
