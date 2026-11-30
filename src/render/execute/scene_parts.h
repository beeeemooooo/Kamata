#pragma once
// A frame's scene pass in parts (K10 deck pacing, docs/status/k10/deck-pacing.md 3). On the Steam Deck a picture's recording and the GPU's work run one after the other (the swap chain holds one frame), and
// the recording of a busy picture (a pack of cars in view) is the longest stretch of the picture: the GPU idles while the CPU records, and works while the CPU only waits for the next flip. Recording the scene pass
// as a few command lists, each submitted as soon as it is recorded, lets the GPU start on the first draws while the CPU records the rest.
//
// The split is decided here, from the stream alone (no clock, no device state, no thread count): the same stream gives the same parts on every run, so a replay's pictures do not depend on the machine. A part is a
// range of the draws in the order the executor records them (the pass kinds in order, each one's draws in order); the cuts fall at draw boundaries, where the executor can start a list from a state it knows
// (`Executor::recordPart`). The picture is the same whatever the parts: the same draws in the same order, only in more lists.
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "render/frontend/command_stream.h"

namespace kamata::render {

// A position in the draws of a stream: before draw `draw` of pass kind `pass`. `{kPassCount, 0}` is the end.
struct DrawCut {
  std::uint32_t pass = 0;
  std::uint32_t draw = 0;
  friend bool operator==(const DrawCut&, const DrawCut&) = default;
};

constexpr DrawCut kSceneStart{0, 0};
constexpr DrawCut kSceneEnd{static_cast<std::uint32_t>(kPassCount), 0};

// The draws from `begin` up to (not including) `end`.
struct ScenePart {
  DrawCut begin = kSceneStart;
  DrawCut end = kSceneEnd;
  bool first() const { return begin == kSceneStart; }   // the part that clears the targets and starts the frame (constants, skin, ray tracing)
  bool last() const { return end == kSceneEnd; }        // the part the frame's post passes follow
  friend bool operator==(const ScenePart&, const ScenePart&) = default;
};

// The scene as one part: the executor's whole pass in one list (what `Executor::record` records).
constexpr ScenePart wholeScene() { return {}; }

// How many calls a draw of pass kind `pass` makes to the driver, relative to a plain draw: the weight a part's size is counted in. A plain draw is one weight (a pipeline, root constants, a draw); the shadow
// volume's draws are three steps each (`ScenePipelines::shadow`). The material's own second step (an alpha-tested draw) is not known to the stream and is not counted.
std::uint32_t drawWeightOfPass(std::size_t pass);

// The draws of pass kind `pass` that `part` holds, in order (none for a pass outside the part).
std::span<const Draw> drawsOfPart(const CommandStream& stream, const ScenePart& part, std::size_t pass);

// The weight of a part of a stream.
std::uint64_t weightOfPart(const CommandStream& stream, const ScenePart& part);

// The measured cost of one more list: about 0.25 ms of the driver's submit, against about 2 us of recording for each draw (docs/status/k10/deck-pacing.md 3, measured on the Deck, 1000 to 2100 draws a picture at
// a race start, 400 to 1100 later). A part under this many draws costs more to submit than it saves: 400 draws record in about 0.85 ms, 3 times the submit.
constexpr std::uint32_t kMinWeightPerPart = 400;
// How many parts a recorder asks for when nothing says otherwise.
constexpr unsigned kDefaultSceneParts = 3;

// The parts of `stream`'s scene pass for at most `wanted` parts: as many as the stream's weight allows at `kMinWeightPerPart` each (so a picture of a few hundred draws is one part and takes today's path), cut
// at equal shares of the weight. One part (`wholeScene`) for `wanted` of 0 or 1, for a stream with ray tracing on (its passes interrupt the scene's pass at places that belong to one list), and for a stream with too few draws.
// The parts follow one another and cover the draws exactly once.
std::vector<ScenePart> planSceneParts(const CommandStream& stream, unsigned wanted, std::uint32_t minWeight = kMinWeightPerPart);

}  // namespace kamata::render
