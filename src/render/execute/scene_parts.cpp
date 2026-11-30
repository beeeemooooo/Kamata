#include "render/execute/scene_parts.h"

#include <algorithm>

namespace kamata::render {

std::uint32_t drawWeightOfPass(std::size_t pass) { return kPassInfo[pass].shading == PassShading::Shadow ? 3u : 1u; }

std::span<const Draw> drawsOfPart(const CommandStream& stream, const ScenePart& part, std::size_t pass) {
  if (pass < part.begin.pass || pass > part.end.pass) return {};
  const std::vector<Draw>& draws = stream.draws[pass];
  const std::size_t from = pass == part.begin.pass ? std::min<std::size_t>(part.begin.draw, draws.size()) : 0;
  const std::size_t to = pass == part.end.pass ? std::min<std::size_t>(part.end.draw, draws.size()) : draws.size();
  return to > from ? std::span<const Draw>(draws).subspan(from, to - from) : std::span<const Draw>();
}

std::uint64_t weightOfPart(const CommandStream& stream, const ScenePart& part) {
  std::uint64_t weight = 0;
  for (std::size_t pass = part.begin.pass; pass < kPassCount && pass <= part.end.pass; ++pass) weight += std::uint64_t{drawWeightOfPass(pass)} * drawsOfPart(stream, part, pass).size();
  return weight;
}

std::vector<ScenePart> planSceneParts(const CommandStream& stream, unsigned wanted, std::uint32_t minWeight) {
  const std::uint64_t total = weightOfPart(stream, wholeScene());
  const std::uint64_t affordable = minWeight == 0 ? wanted : total / minWeight;
  const std::uint64_t count = stream.rayTracing.on ? 1 : std::min<std::uint64_t>(wanted, affordable);
  if (count <= 1) return {wholeScene()};
  std::vector<ScenePart> parts;
  DrawCut start = kSceneStart;
  std::uint64_t before = 0;   // the weight of the draws passed
  for (std::size_t pass = 0; pass < kPassCount && parts.size() + 1 < count; ++pass) {
    for (std::size_t draw = 0; draw < stream.draws[pass].size() && parts.size() + 1 < count; ++draw) {
      const DrawCut here{static_cast<std::uint32_t>(pass), static_cast<std::uint32_t>(draw)};
      if (here != start && before * count >= total * (parts.size() + 1)) {   // the next equal share of the weight begins here
        parts.push_back({start, here});
        start = here;
      }
      before += drawWeightOfPass(pass);
    }
  }
  parts.push_back({start, kSceneEnd});
  return parts;
}

}  // namespace kamata::render
