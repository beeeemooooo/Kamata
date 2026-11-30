// The scene pass's parts (src/render/execute/scene_parts.h; K10 deck pacing): the split of a stream's draws into command lists is decided from the stream alone. The parts follow one another and cover every draw
// once, in the executor's order; one part is the whole pass (today's path); the same stream gives the same parts; a stream with few draws, or with ray tracing on, is not cut; the cuts fall at equal shares of the
// weight (the shadow volume's draws weigh three). No device.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "render/execute/scene_parts.h"

using namespace kamata::render;

int g_failures = 0;

namespace {

CommandStream streamOf(std::uint32_t course0, std::uint32_t course1, std::uint32_t glow, std::uint32_t cars, std::uint32_t shadows) {
  CommandStream stream;
  stream.draws[static_cast<std::size_t>(PassKind::Course0)].resize(course0);
  stream.draws[static_cast<std::size_t>(PassKind::Course1)].resize(course1);
  stream.draws[static_cast<std::size_t>(PassKind::CourseGlow2)].resize(glow);
  stream.draws[static_cast<std::size_t>(PassKind::CarBodies)].resize(cars);
  stream.draws[static_cast<std::size_t>(PassKind::Shadows)].resize(shadows);
  return stream;
}

// Every draw of the stream, as (pass, index), in the executor's order.
std::vector<DrawCut> allDraws(const CommandStream& stream) {
  std::vector<DrawCut> out;
  for (std::size_t p = 0; p < kPassCount; ++p)
    for (std::size_t d = 0; d < stream.draws[p].size(); ++d) out.push_back({static_cast<std::uint32_t>(p), static_cast<std::uint32_t>(d)});
  return out;
}

// The draws the parts hold, one after the other: they must be `allDraws`.
std::vector<DrawCut> drawsOfParts(const CommandStream& stream, const std::vector<ScenePart>& parts) {
  std::vector<DrawCut> out;
  for (const ScenePart& part : parts)
    for (std::size_t p = 0; p < kPassCount; ++p)
      for (std::size_t d = 0; d < drawsOfPart(stream, part, p).size(); ++d) {
        const std::uint32_t first = p == part.begin.pass ? part.begin.draw : 0;
        out.push_back({static_cast<std::uint32_t>(p), first + static_cast<std::uint32_t>(d)});
      }
  return out;
}

void aFewDrawsAreOnePart() {
  const CommandStream small = streamOf(100, 50, 3, 20, 4);   // 177 draws, weight 185
  const std::vector<ScenePart> parts = planSceneParts(small, 3);
  CHECK(parts.size() == 1 && parts[0] == wholeScene() && parts[0].first() && parts[0].last());
  CHECK(planSceneParts(CommandStream{}, 3).size() == 1);   // no draws at all
  const CommandStream big = streamOf(900, 100, 0, 100, 0);
  CHECK(planSceneParts(big, 0).size() == 1 && planSceneParts(big, 1).size() == 1);   // N of 0 or 1 asks for today's path whatever the draws
}

void aBusyStreamIsCutAtEqualShares() {
  const CommandStream busy = streamOf(900, 100, 0, 200, 0);   // 1200 draws, weight 1200: three parts of 400
  const std::vector<ScenePart> parts = planSceneParts(busy, 3);
  CHECK(parts.size() == 3 && parts[0].first() && !parts[0].last() && !parts[1].first() && !parts[1].last() && !parts[2].first() && parts[2].last());
  CHECK(parts[0].end == parts[1].begin && parts[1].end == parts[2].begin);   // they follow one another
  for (const ScenePart& part : parts) CHECK(weightOfPart(busy, part) == 400);
  CHECK(parts[0].end == (DrawCut{static_cast<std::uint32_t>(PassKind::Course0), 400}));   // inside a pass: the cut is a draw of it
  CHECK(planSceneParts(busy, 2).size() == 2 && planSceneParts(busy, 8).size() == 3);   // 1200 / 400: no more parts than the weight allows
  CHECK(planSceneParts(streamOf(500, 100, 0, 100, 0), 3).size() == 1);   // 700: one part's 400 and not two of them
  CHECK(planSceneParts(streamOf(500, 100, 0, 200, 0), 3).size() == 2);   // 800: two
}

void thePartsCoverTheDrawsOnceInOrder() {
  for (const CommandStream& stream : {streamOf(900, 100, 7, 200, 30), streamOf(1, 1, 1, 1000, 1), streamOf(0, 0, 0, 0, 450), streamOf(1000, 0, 0, 0, 0)}) {
    for (const unsigned wanted : {2u, 3u, 4u, 6u}) {
      const std::vector<ScenePart> parts = planSceneParts(stream, wanted);
      CHECK(!parts.empty() && parts.front().first() && parts.back().last() && drawsOfParts(stream, parts) == allDraws(stream));
      for (std::size_t i = 1; i < parts.size(); ++i) CHECK(parts[i - 1].end == parts[i].begin && !(parts[i].begin == parts[i].end));
      std::uint64_t total = 0;
      for (const ScenePart& part : parts) total += weightOfPart(stream, part);
      CHECK(total == weightOfPart(stream, wholeScene()));
    }
  }
  const CommandStream forced = streamOf(5, 5, 0, 5, 0);   // a part of one weight forces cuts in a small stream (the GPU test's way)
  const std::vector<ScenePart> every = planSceneParts(forced, 64, 1);
  CHECK(every.size() == 15 && drawsOfParts(forced, every) == allDraws(forced));
}

void theShadowVolumeWeighsThree() {
  const CommandStream shadows = streamOf(0, 0, 0, 0, 600);   // 600 draws of weight 3: 1800
  CHECK(weightOfPart(shadows, wholeScene()) == 1800 && drawWeightOfPass(static_cast<std::size_t>(PassKind::Shadows)) == 3 && drawWeightOfPass(static_cast<std::size_t>(PassKind::Course0)) == 1);
  const std::vector<ScenePart> parts = planSceneParts(shadows, 3);
  CHECK(parts.size() == 3 && weightOfPart(shadows, parts[0]) == 600 && weightOfPart(shadows, parts[1]) == 600 && weightOfPart(shadows, parts[2]) == 600);
}

void aStreamWithRayTracingIsOnePart() {
  CommandStream traced = streamOf(900, 100, 0, 200, 0);
  traced.rayTracing.on = true;
  CHECK(planSceneParts(traced, 3).size() == 1 && planSceneParts(traced, 64, 1).size() == 1);   // its passes interrupt the scene's pass inside one list
}

void theSameStreamGivesTheSameParts() {
  const CommandStream a = streamOf(900, 100, 7, 200, 30), b = streamOf(900, 100, 7, 200, 30);
  CHECK(planSceneParts(a, 3) == planSceneParts(b, 3) && planSceneParts(a, 3) == planSceneParts(a, 3));
}

}  // namespace

int main() {
  aFewDrawsAreOnePart();
  aBusyStreamIsCutAtEqualShares();
  thePartsCoverTheDrawsOnceInOrder();
  theShadowVolumeWeighsThree();
  aStreamWithRayTracingIsOnePart();
  theSameStreamGivesTheSameParts();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
