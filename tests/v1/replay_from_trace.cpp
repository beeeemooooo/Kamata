// A replay file (docs/formats/REPLAY.md) from a FULL-STATE TICK TRACE (K6 M0): what `v1_replay_from_tree` makes from every call of a tree recording, made from the first call's
// image (a tree recording of the first calls: `RRV_ORACLE_TREE_TICKS=first:2`) and the pad records the trace holds at the end of every tick of the update tree. The start block comes
// from the hub's words at the first call (`startBlockFromFirstCall`, shared with the tree tool), so a recording of a mode the menu did not choose gets the start block its words make.
// The records are the ones the tree tool writes: record 0 is the first call's sample, record t the sample of call t - 1, whose pads are those at the end of its tick (the pad step of
// the tick comes before the tree). Proved on r4: the file equals the one the tree tool made from the whole-race snapshots.
//
//   v1_replay_from_trace <out.krpl> <ticks.kotk> <tree.kotr> [--build-id TEXT] [--last-tick T]
//   exit 0 written, 1 the trace is not one a run can start from, 2 an error, 77 no file
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "core/maths_fingerprint.h"
#include "core/replay.h"
#include "host/race_start.h"
#include "pad_samples.h"
#include "read_file.h"
#include "replay_start.h"
#include "sim/pad_sample.h"
#include "trace_image.h"

namespace {

namespace v1 = kamata::v1;
namespace sim = kamata::sim;

void appendSamples(std::vector<std::uint8_t>& inputs, const sim::PadSamples& samples) {
  for (const sim::PadSample& sample : samples) {
    std::array<std::uint8_t, sim::kPadSampleBytes> bytes{};
    sim::encodePadSample(sample, bytes);
    inputs.insert(inputs.end(), bytes.begin(), bytes.end());
  }
}

}  // namespace

int main(int argc, char** argv) {
  std::string buildId = "k3-s2 tree-import";  // the tree tool's, so that the two tools' files can be compared byte for byte
  std::vector<const char*> paths;
  int padShift = 0;   // record r takes the end of tick firstTick + r + padShift
  std::uint32_t lastTick = 0xFFFFFFFFu;   // the last tick whose call is kept
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--build-id") == 0 && i + 1 < argc) buildId = argv[++i];
    else if (std::strcmp(argv[i], "--pad-shift") == 0 && i + 1 < argc) padShift = std::atoi(argv[++i]);
    else if (std::strcmp(argv[i], "--last-tick") == 0 && i + 1 < argc) lastTick = static_cast<std::uint32_t>(std::strtoul(argv[++i], nullptr, 10));
    else paths.push_back(argv[i]);
  }
  if (paths.size() != 3) {
    std::printf("usage: v1_replay_from_trace <out.krpl> <ticks.kotk> <tree.kotr> [--build-id TEXT]\n");
    return 2;
  }
  std::vector<std::uint8_t> traceBytes, treeBytes;
  if (!v1::readFileBytes(paths[1], traceBytes) || !v1::readFileBytes(paths[2], treeBytes)) {
    std::printf("SKIP: needs the trace and the tree recording\n");
    return 77;
  }
  auto image = std::make_unique<v1::TraceImage>();
  if (const std::string why = image->open(traceBytes, treeBytes); !why.empty()) {
    std::printf("ERROR: %s\n", why.c_str());
    return 2;
  }
  std::vector<std::string> errors;
  const auto base = v1::loadState(image->memory(), errors);
  if (!base || !errors.empty()) {
    std::printf("ERROR: the first call's image does not load: %s\n", errors.empty() ? "no state" : errors.front().c_str());
    return 2;
  }
  kamata::core::Replay replay;
  kamata::host::RaceStart start;
  std::vector<std::uint8_t> setupRecords;
  if (const std::string why = v1::startBlockFromFirstCall(image->machine(), *base, start, setupRecords); !why.empty()) {
    std::printf("ERROR: %s\n", why.c_str());
    return 2;
  }
  const std::uint32_t firstTick = image->baseTick(), firstFrameWord = base->words.frameWord;
  // The pads a call enters with are the pad records of the end of the NEXT tick (measured on r4: the tree tool's record r equals the trace's pad words at the end of tick
  // firstTick + r; the pad read of a tick lands in the records after the tick's own call and its end-of-tick dump). So the samples are collected for every tick from the first
  // call's, one tick past the last call, and record r (r >= 2) is the end of tick firstTick + r; records 0 and 1 are the first call's own sample (the image).
  std::vector<sim::PadSamples> ends;
  std::uint32_t calls = 0;
  bool introSeen = false;
  std::int64_t frameDelta = 0;
  while (image->next()) {
    const std::uint32_t tick = image->tick();
    if (tick < firstTick) continue;
    if (tick != firstTick + ends.size()) break;
    const bool treeTick = image->treeCalls() != 0 && tick <= lastTick;
    errors.clear();
    auto here = v1::loadState(image->memory(), errors);
    if (!here || !errors.empty()) {
      std::printf("ERROR: tick %u does not load: %s\n", tick, errors.empty() ? "no state" : errors.front().c_str());
      return 2;
    }
    ends.push_back(v1::samplesOf(*here));
    if (!treeTick) break;   // the tick after the last call is kept for its pads only
    // The frame word at the end of a tick against the call's entry: a constant (checked, not assumed).
    const std::int64_t delta = static_cast<std::int64_t>(here->words.frameWord) - static_cast<std::int64_t>(firstFrameWord + calls);
    if (calls == 0) frameDelta = delta;
    else if (delta != frameDelta) {
      std::printf("the frame word is %u at the end of tick %u, expected %lld from the first call: not one a call\n", here->words.frameWord, tick, static_cast<long long>(firstFrameWord + calls + frameDelta));
      return 1;
    }
    // The intro's end, as `v1_replay_from_tree` finds it from the call's entry state: the intro camera's request is made before the tree in its tick, so the end of the tick shows it too.
    if (!introSeen && calls != 0 && here->race.modeSeen == 1 && here->race.gameMode == 0) {
      introSeen = true;
      start.introTicks = calls + 1;
    }
    ++calls;
  }
  appendSamples(replay.inputs, v1::samplesOf(*base));  // record 0: the tick before the first call, with the first call's sample
  appendSamples(replay.inputs, v1::samplesOf(*base));  // record 1: the first call's
  for (std::uint32_t r = 2; r <= calls; ++r) appendSamples(replay.inputs, ends[std::min<std::size_t>(static_cast<std::size_t>(std::max<int>(0, static_cast<int>(r) + padShift)), ends.size() - 1)]);
  if (!image->error().empty()) {
    std::printf("ERROR: %s\n", image->error().c_str());
    return 2;
  }
  replay.header.seed = start.seed;
  replay.header.maths_hash = kamata::core::mathsFingerprint();
  replay.header.port_count = sim::kPadCount;
  replay.header.record_size = sim::kPadSampleBytes;
  replay.header.build_id = buildId;
  replay.header.race_start = kamata::host::encodeRaceStart(start);
  replay.header.controls = setupRecords;
  const auto bytes = kamata::core::encodeReplay(replay);
  if (!bytes.ok()) {
    std::printf("ERROR: %s\n", bytes.error.c_str());
    return 2;
  }
  std::ofstream out(paths[0], std::ios::binary);
  out.write(reinterpret_cast<const char*>(bytes.value.data()), static_cast<std::streamsize>(bytes.value.size()));
  if (!out) {
    std::printf("ERROR: cannot write %s\n", paths[0]);
    return 2;
  }
  std::printf("%s: %zu records (%u calls), intro ends at record %u, frame word starts at %u, seed %u, frame word at the end of a tick is the call's entry %+lld\n", paths[0], replay.tickCount(), calls,
              start.introTicks, start.frameWordStart, start.seed, static_cast<long long>(frameDelta));
  return 0;
}
