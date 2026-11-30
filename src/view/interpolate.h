#pragma once
// Between two ticks (docs/behaviour/view.md 2): the picture at `alpha` of the way from the facts of the previous tick to those of the
// current one. The renderer calls it for the picture and keeps both ticks' facts for its motion vectors. Pure; uses no host sine, cosine
// or arc function, so one pair of facts and one alpha give the same result on every compiler.
#include "core/status.h"
#include "view/view_facts.h"

namespace kamata::view {

// What the interpolation does to each part:
//   positions, the fields of view and distances, the wheel anchors and steering: a straight blend;
//   rotations: the normalised blend of the quaternions along the shorter arc (`blend`); equal rotation rows are kept as they are;
//   a wheel's spin: the current angle taken back by the unfinished part of the tick's own step, `spin - (1 - alpha) * spinStep`
//     (not reduced to a turn: the consumer takes its sine and cosine);
//   the mode, the model, tint, detail and visibility, the course blocks, light, fog and HUD: those of the current tick (a number that is
//     chosen, not measured, does not pass through values in between).
//   a scenery object's parts: like a car's pose, when the previous facts hold the same object (the same slot and generation); the object's light, type and the rest are the current tick's;
// The ends are exact: alpha 0 gives `previous` and alpha 1 gives `current`, bit for bit. A cut (the generation of the scene, the
// camera or a car differs between the two ticks, or a car appears or goes; a scenery object whose slot or generation differs) is never blended: for alpha above 0 that part of the
// picture is the current tick's.
// Preconditions: 0 <= alpha <= 1 (a caller that clamps does so before; asserted) and both facts `withinCapacity` (asserted).
ViewFacts interpolate(const ViewFacts& previous, const ViewFacts& current, float alpha);

// A frame at `alpha`: each view is blended as above, from the same view of the previous tick. A change in the number of views is a cut of the whole frame (the current tick's, for alpha above 0). Each view keeps its own
// cut counters, so a view's history is dropped on its own cut and no other's. The alpha as above (asserted). A frame over its capacity (`withinCapacity`) or whose views do not hold one scene (`sameScene`) is
// refused, saying which, with `out` untouched: the frames are run-time input. The result is written into `out` (a frame is about 190 KB per view: it is never returned by value or held on the stack). `out` must not be
// `previous` or `current` (asserted).
[[nodiscard]] core::Status interpolate(const FrameFacts& previous, const FrameFacts& current, float alpha, FrameFacts& out);

// The three questions a renderer asks of two ticks: did the whole picture jump, did the camera, did car `index` (a car present in
// only one of the two counts as a jump).
bool sceneCut(const ViewFacts& previous, const ViewFacts& current);
bool cameraCut(const ViewFacts& previous, const ViewFacts& current);
bool carCut(const ViewFacts& previous, const ViewFacts& current, int index);

// The object of `previous` that `object` (of the later facts) is the later tick of, which is the one with its slot and generation, or none (a new object, or one that started over: a jump).
const SceneryObjectFacts* sameSceneryObject(const SceneryFacts& previous, const SceneryObjectFacts& object);

}  // namespace kamata::view
