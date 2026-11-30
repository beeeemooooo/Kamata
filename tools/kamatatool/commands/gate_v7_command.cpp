#include "commands/gate_v7_command.h"

#include <array>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "command.h"
#include "parse_number.h"
#include "core/hash.h"
#include "core/value_hash.h"
#include "expectations.h"
#include "host/hash_chain.h"
#include "host/options.h"
#include "host/prepared_race.h"
#include "host/steady_clock.h"
#include "host/tick_step.h"
#include "render/frontend/command_stream.h"
#include "view/view_hash.h"

namespace kamata::tool {
namespace {

// The frames of a tick and the alpha of each (K3 plan 3.10: N frames a tick, alpha from a table; the windowed run's `--deterministic` takes the same table).
constexpr std::array<float, 4> kAlphaTable = {0.0f, 0.25f, 0.5f, 0.75f};

const char* const kUsage =
    "usage: kamatatool gate-v7 <disc: CHD or folder> [--replay file.krpl] [--ticks N] [--threads N] [--list file] [--expect key=value]...\n";

struct Options {
  std::string disc, replay, list;
  std::uint64_t ticks = UINT64_MAX;
  unsigned threads = 8;
  Expectations expectations;
};

bool parseOptions(std::span<const std::string_view> args, Options& options) {
  if (args.empty()) {
    std::fprintf(stderr, "%s", kUsage);
    return false;
  }
  options.disc = std::string(args[0]);
  for (std::size_t i = 1; i < args.size(); ++i) {
    const std::string_view arg = args[i];
    std::uint64_t value = 0;
    if (arg == "--replay" && i + 1 < args.size()) {
      options.replay = std::string(args[++i]);
    } else if (arg == "--list" && i + 1 < args.size()) {
      options.list = std::string(args[++i]);
    } else if (arg == "--ticks" && i + 1 < args.size() && parseWholeNumber(args[i + 1], value)) {
      options.ticks = value;
      ++i;
    } else if (arg == "--threads" && i + 1 < args.size() && parseWholeNumber(args[i + 1], value) && value >= 1 && value <= 9999) {
      options.threads = static_cast<unsigned>(value);
      ++i;
    } else if (arg == "--expect" && i + 1 < args.size()) {
      if (!options.expectations.add(args[++i])) return false;
    } else {
      std::fprintf(stderr, "kamatatool: unknown or incomplete argument '%s'\n%s", std::string(arg).c_str(), kUsage);
      return false;
    }
  }
  return true;
}

// What one run of the race gave, hash by hash.
struct RunHashes {
  std::vector<std::uint64_t> frames;   // `hashCommandStream` of every frame built, in order
  std::vector<std::uint64_t> facts;    // `hashFrameFacts` of every tick
  std::uint64_t replayHash = 0;
  std::uint64_t ticks = 0;
  std::string refusal;
};

// Prepares the race with the load on `threads` threads and runs it, building the table's frames of every tick that has a camera.
core::Outcome<RunHashes> runOnce(const Options& options, unsigned threads) {
  using Result = core::Outcome<RunHashes>;
  host::RaceOptions race;
  race.replay = options.replay;
  race.threads = threads;
  race.maxTicks = options.ticks;
  const host::SteadyClock clock;
  auto prepared = host::prepareRace(race, options.disc, clock);
  if (!prepared.ok()) return Result::failure(prepared.error);
  RunHashes out;
  host::HashChain replay;
  const host::RaceSource& source = prepared.value.source;
  for (std::uint64_t tick = 0; tick < source.ticks() && tick < options.ticks; ++tick) {
    const host::TickResult stepped = host::stepTick(*prepared.value.session, source, tick, replay, std::nullopt);
    if (stepped.kind == host::TickKind::BadInput) return Result::failure(stepped.message);
    if (stepped.kind == host::TickKind::Ended) break;
    if (stepped.kind == host::TickKind::Refused) {
      out.refusal = stepped.message;
      break;
    }
    const auto factsHash = view::hashFrameFacts(prepared.value.session->current());
    if (!factsHash.ok()) return Result::failure("tick " + std::to_string(tick) + ": " + factsHash.error);
    out.facts.push_back(factsHash.value);
    for (const float alpha : kAlphaTable) {
      const auto built = prepared.value.frames->buildViews(prepared.value.session->previous(), prepared.value.session->current(), alpha);
      if (!built.ok()) return Result::failure(built.error);
      for (std::uint32_t v = 0; v < built.value.count; ++v) out.frames.push_back(render::hashCommandStream(*built.value.stream[v]));
    }
    ++out.ticks;
  }
  out.replayHash = replay.value();
  return Result::success(std::move(out));
}

std::uint64_t digestOf(const std::vector<std::uint64_t>& hashes) {
  host::HashChain chain;
  for (const std::uint64_t h : hashes) chain.add(h);
  return chain.value();
}

// The index of the first element two lists differ at (their common length when one is a prefix of the other); the lists' size when they are equal.
std::size_t firstDifference(const std::vector<std::uint64_t>& a, const std::vector<std::uint64_t>& b) {
  const std::size_t common = a.size() < b.size() ? a.size() : b.size();
  for (std::size_t i = 0; i < common; ++i)
    if (a[i] != b[i]) return i;
  return a.size() == b.size() ? a.size() : common;
}

}  // namespace

int runGateV7(std::span<const std::string_view> args) {
  Options options;
  if (!parseOptions(args, options)) return kExitError;
  struct Lane {
    const char* name;
    unsigned threads;
    RunHashes hashes;
  };
  std::array<Lane, 3> lanes = {{{"run A", 1, {}}, {"run B (again)", 1, {}}, {"run C", options.threads, {}}}};
  for (Lane& lane : lanes) {
    auto run = runOnce(options, lane.threads);
    if (!run.ok()) {
      std::fprintf(stderr, "kamatatool: %s: %s\n", lane.name, run.error.c_str());
      return kExitError;
    }
    lane.hashes = std::move(run.value);
    std::printf("%s (load on %u thread%s): %llu ticks, %zu frames (%zu a tick at alpha 0, 0.25, 0.5, 0.75), replay hash %s, facts digest %s, stream digest %s%s\n", lane.name, lane.threads,
                lane.threads == 1 ? "" : "s", static_cast<unsigned long long>(lane.hashes.ticks), lane.hashes.frames.size(), kAlphaTable.size(), core::toHex16(lane.hashes.replayHash).c_str(),
                core::toHex16(digestOf(lane.hashes.facts)).c_str(), core::toHex16(digestOf(lane.hashes.frames)).c_str(),
                lane.hashes.refusal.empty() ? "" : (", REFUSED: " + lane.hashes.refusal).c_str());
  }
  if (!options.list.empty()) {
    std::ofstream list(options.list);
    if (!list) {
      std::fprintf(stderr, "kamatatool: cannot write %s\n", options.list.c_str());
      return kExitError;
    }
    for (std::size_t i = 0; i < lanes[0].hashes.frames.size(); ++i) list << i << ' ' << core::toHex16(lanes[0].hashes.frames[i]) << '\n';
  }

  bool equal = !lanes[0].hashes.facts.empty();   // a run with no tick proves nothing; one with no camera (the demo) has facts and no frames, and says so
  const auto compare = [&](const Lane& a, const Lane& b) {
    const std::size_t frame = firstDifference(a.hashes.frames, b.hashes.frames), tick = firstDifference(a.hashes.facts, b.hashes.facts);
    if (frame != a.hashes.frames.size() || frame != b.hashes.frames.size()) {
      std::printf("DIFFERENT: %s and %s: the first frame that differs is %zu (%s against %s)\n", a.name, b.name, frame,
                  frame < a.hashes.frames.size() ? core::toHex16(a.hashes.frames[frame]).c_str() : "missing", frame < b.hashes.frames.size() ? core::toHex16(b.hashes.frames[frame]).c_str() : "missing");
      equal = false;
    }
    if (tick != a.hashes.facts.size() || tick != b.hashes.facts.size()) {
      std::printf("DIFFERENT: %s and %s: the first tick whose facts differ is %zu\n", a.name, b.name, tick);
      equal = false;
    }
    if (a.hashes.replayHash != b.hashes.replayHash) {
      std::printf("DIFFERENT: %s and %s: the replay hash\n", a.name, b.name);
      equal = false;
    }
  };
  compare(lanes[0], lanes[1]);
  compare(lanes[0], lanes[2]);
  std::printf("V7 %s: %zu frames, the stream hash of each equal in two runs and at 1 and %u threads; stream digest %s\n", equal ? "stable" : "NOT stable", lanes[0].hashes.frames.size(), options.threads,
              core::toHex16(digestOf(lanes[0].hashes.frames)).c_str());

  const auto figure = [&lanes](const std::string& key) -> std::string {
    if (key == "stream_digest") return core::toHex16(digestOf(lanes[0].hashes.frames));
    if (key == "facts_digest") return core::toHex16(digestOf(lanes[0].hashes.facts));
    if (key == "replay_hash") return core::toHex16(lanes[0].hashes.replayHash);
    if (key == "frames") return std::to_string(lanes[0].hashes.frames.size());
    return std::string();
  };
  return options.expectations.check(figure, equal ? kExitOk : kExitDiffers);
}

}  // namespace kamata::tool
