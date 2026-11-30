#pragma once
// Work split by fixed index (plan, section 5: native asset hashes are stable across thread counts).
//
// The items 0..count-1 are cut into contiguous blocks, one per part, by arithmetic on the numbers given alone (the count, or the
// items' weights): the cut never depends on which thread is quicker. A part writes only the slots of its own items (a vector
// sized before the run), and the caller reduces the slots in index order after every part has finished, so the result is the
// same for every thread count. A part's work must not throw.
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <thread>
#include <vector>

namespace kamata::core {

struct IndexRange {
  std::size_t begin = 0;
  std::size_t end = 0;  // one past the last item
};

// The blocks when items of unequal cost are split into `parts` contiguous blocks of about equal total weight: block p starts at
// the first item with at least p/parts of the whole weight before it. Some blocks may be empty (equal weights give equal counts,
// within one).
inline std::vector<IndexRange> splitByWeight(std::span<const std::uint64_t> weights, std::size_t parts) {
  if (parts == 0) return {};
  std::uint64_t total = 0;
  for (std::uint64_t w : weights) total += w;
  std::vector<std::size_t> starts(parts + 1, weights.size());
  std::uint64_t before = 0;  // the weight of the items before `item`
  std::size_t part = 0;
  for (std::size_t item = 0; item <= weights.size() && part < parts; ++item) {
    while (part < parts && before >= total * part / parts) starts[part++] = item;
    if (item < weights.size()) before += weights[item];
  }
  std::vector<IndexRange> blocks(parts);
  for (std::size_t p = 0; p < parts; ++p) blocks[p] = {starts[p], starts[p + 1]};
  return blocks;
}

// Runs work(part, block) for every block, the first on the calling thread, and returns when all are done. No blocks, no work.
template <class Work>
void runBlocks(const std::vector<IndexRange>& blocks, Work&& work) {
  if (blocks.empty()) return;
  std::vector<std::jthread> others;  // joined when it goes out of scope, whatever happens
  for (std::size_t part = 1; part < blocks.size(); ++part) {
    others.emplace_back([&work, &blocks, part] { work(part, blocks[part]); });
  }
  work(std::size_t{0}, blocks[0]);
}

// Runs work(index) for every index 0..count-1 on `threads` threads (the calling thread one of them), each thread taking the next index not yet taken, and returns when all are done. Which thread runs
// which item depends on which is quicker, unlike `runBlocks`: use it for items whose costs cannot be told beforehand, and only where an item writes the slot of its own index alone and the caller
// reduces the slots in index order afterwards, so that the result is still the same for every thread count. The work must not throw.
template <class Work>
void runPulled(std::size_t count, unsigned threads, Work&& work) {
  std::atomic<std::size_t> next{0};
  const auto pull = [&] {
    for (std::size_t i = next++; i < count; i = next++) work(i);
  };
  std::vector<std::jthread> others;  // joined when it goes out of scope, whatever happens
  for (std::size_t part = 1; part < std::max<std::size_t>(1, std::min<std::size_t>(threads, count)); ++part) others.emplace_back(pull);
  pull();
}

// The number of parts for `count` items on `threads` threads: no more parts than items, at least one.
inline std::size_t partsFor(std::size_t count, unsigned threads) { return std::max<std::size_t>(1, std::min<std::size_t>(threads, count)); }

}  // namespace kamata::core
