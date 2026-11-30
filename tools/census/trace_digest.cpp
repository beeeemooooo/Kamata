// trace_digest: per-tick digests of the first N ranges of an oracle tick trace (.kotk, docs/formats/ORACLE_TRACE.md).
//
//   kamata_trace_digest TRACE.kotk N OUT.tsv
//
// Replays the delta (or full) payload, and for every tick writes: tick index, the game's counter, tree calls, the stored
// payload hash (all ranges), the FNV-1a 64 over the bytes of ranges [0, N) in order, and the same over ranges [N, n).
// With N = the number of ranges of K0's list, the first digest is the one the K0/K1 traces' payload hash is made of, so
// two traces of different range lists can be compared on the shared prefix. Prints the chained hash of the first digests.
// The trace is read by `oracle_import::OracleTraceReader`, the one checked reader (D70).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

#include "oracle_import/oracle_trace.h"

namespace {

using namespace kamata::oracle_import;

constexpr std::uint64_t kFnvOffset = 0xCBF29CE484222325ull;

std::uint64_t fnv(const std::vector<std::uint8_t>& bytes, std::uint64_t h) {
  for (const std::uint8_t b : bytes) h = (h ^ b) * 0x100000001B3ull;
  return h;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) {
    std::fprintf(stderr, "usage: kamata_trace_digest TRACE N OUT\n");
    return 1;
  }
  std::ifstream in(argv[1], std::ios::binary);
  if (!in) {
    std::fprintf(stderr, "cannot open %s\n", argv[1]);
    return 1;
  }
  const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const std::size_t prefix = std::strtoul(argv[2], nullptr, 10);
  auto opened = OracleTraceReader::open(file);
  if (!opened.ok()) {
    std::fprintf(stderr, "%s\n", opened.error.c_str());
    return 1;
  }
  OracleTraceReader& reader = opened.value;
  if (reader.dataMode() == 0) {
    std::fprintf(stderr, "a hash-only trace has no bytes\n");
    return 1;
  }
  FILE* out = std::fopen(argv[3], "w");
  if (out == nullptr) {
    std::fprintf(stderr, "cannot write %s\n", argv[3]);
    return 1;
  }
  OracleRangeImage image(reader.ranges());
  std::fprintf(out, "tick\tcounter\ttree_calls\tstored_payload\tprefix_digest\trest_digest\n");
  std::uint64_t chain = kFnvOffset;
  std::uint64_t ticks = 0;
  for (;;) {
    OracleTick tick;
    const auto more = reader.next(tick, [&image](const OracleRun& run) { image.apply(run); });
    if (!more.ok()) {
      std::fprintf(stderr, "%s\n", more.error.c_str());
      std::fclose(out);
      return 2;
    }
    if (!more.value) break;
    std::uint64_t a = kFnvOffset, b = kFnvOffset;
    for (std::size_t i = 0; i < image.rangeCount(); ++i) (i < prefix ? a : b) = fnv(image.range(i), i < prefix ? a : b);
    std::fprintf(out, "%llu\t%u\t%u\t%016llx\t%016llx\t%016llx\n", static_cast<unsigned long long>(ticks), tick.tick, tick.tree_calls, static_cast<unsigned long long>(tick.payload_hash),
                 static_cast<unsigned long long>(a), static_cast<unsigned long long>(b));
    for (int byte = 0; byte < 8; ++byte) chain = (chain ^ ((a >> (8 * byte)) & 0xFF)) * 0x100000001B3ull;   // the chain over the digest's eight bytes, little-endian
    ++ticks;
  }
  std::fclose(out);
  std::printf("ticks=%llu ranges=%zu prefix=%zu chain_of_prefix_digests=%016llx\n", static_cast<unsigned long long>(ticks), image.rangeCount(), prefix, static_cast<unsigned long long>(chain));
  return 0;
}
