#include "host/headless_run.h"

#include <cstdint>
#include <string>

#include "host/hash_chain.h"
#include "host/tick_step.h"
#include "render/frontend/command_stream.h"
#include "view/view_hash.h"

namespace kamata::host {

core::Outcome<HeadlessReport> runHeadless(RaceSession& session, FrameBuilder& frames, const RaceSource& source, std::uint64_t maxTicks, const core::Clock& clock, RaceSound* sound) {
  using Result = core::Outcome<HeadlessReport>;
  HeadlessReport report;
  HashChain replayChain, factsChain, streamChain;
  for (std::uint64_t tick = 0; tick < source.ticks() && tick < maxTicks; ++tick) {
    const core::Nanoseconds simulationBegin = clock.now();
    const TickResult stepped = stepTick(session, source, tick, replayChain, std::nullopt, sound);
    report.simulationTime += clock.now() - simulationBegin;
    if (stepped.kind == TickKind::BadInput) return Result::failure(stepped.message);
    if (stepped.kind == TickKind::Ended) {
      report.outcome = stepped.outcome;
      break;
    }
    if (stepped.kind == TickKind::Refused) {
      report.refusal = stepped.message;
      break;
    }
    const core::Outcome<std::uint64_t> factsHash = view::hashFrameFacts(session.current());
    if (!factsHash.ok()) return Result::failure("tick " + std::to_string(tick) + ": " + factsHash.error);
    factsChain.add(factsHash.value);
    const core::Nanoseconds frameBegin = clock.now();
    const auto built = frames.buildViews(session.previous(), session.current(), 1.0f);
    report.frameTime += clock.now() - frameBegin;
    if (!built.ok()) return Result::failure(built.error);
    for (std::uint32_t v = 0; v < built.value.count; ++v) streamChain.add(render::hashCommandStream(*built.value.stream[v]));   // one view: the stream of old; a split frame adds each view's, in order
    ++report.ticks;
  }
  report.replayHash = replayChain.value();
  report.factsHash = factsChain.value();
  report.streamHash = streamChain.value();
  if (sound != nullptr) report.audioHash = sound->hash();
  report.frames = frames.frames();
  report.framesSkipped = frames.skipped();
  return Result::success(report);
}

}  // namespace kamata::host
