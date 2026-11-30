#pragma once
// The frontend (K3 plan 3.4, docs/behaviour/render-frontend.md): a pure function from the view's facts of two ticks, an alpha between them, the
// frame's index, the last frame's history, the settings and the scene to a command stream and the history for the next call. No clock, no random
// number, no global, no thread: the same arguments give the same stream on every run and every compiler (V7), so a recorded race can be hashed
// frame by frame. It includes no graphics API; `execute` (render/execute) records the stream to the RHI.
#include <cstdint>
#include <vector>

#include "core/outcome.h"
#include "render/frontend/character_tick.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/frame_history.h"
#include "render/frontend/layer2d.h"
#include "render/frontend/menu_floor_frame.h"
#include "render/frontend/rt_record.h"
#include "render/frontend/scene.h"
#include "render/frontend/settings.h"
#include "view/cinematic_frame.h"
#include "view/view_facts.h"

namespace kamata::render {

struct FrameInputs {
  const view::ViewFacts& previous;  // the facts of the tick before
  const view::ViewFacts& current;   // the facts of the tick the frame is at or after
  float alpha = 1.0f;               // how far from `previous` to `current`, 0 to 1
  std::uint32_t frameIndex = 0;     // the frame's number in the run: picks the jitter
  const Layer2d& layer;             // the 2D layer for this frame, as its producer made it
  CharacterTick* character = nullptr;   // the opening cinematic's character for this frame, null for every race and demo; the stream takes its table and parts (moved: the tick is the caller's to refill)
  const Layer2d* preGradeLayer = nullptr;      // the 2D layer drawn into the scene's colour before the grade (`CommandStream::preGradeLayer`), null for none
  const MenuFloorFrame* menuFloor = nullptr;   // the menus' car scene's floor for this frame (K8 R1 part 2), null for every race, demo and cinematic
  // The status report's turntable sweep (docs/behaviour/menus/status_report.md, "The turntable sweep"): the second matrix of the shot's key (`host::turntableSweepMatrix`, M / scalar), null in every frame but a turntable's
  // (which has `menuFloor` too). The frame draws the sweep's parts of every visible car and of every model of `menuFloor->models` again in `PassKind::TurntableSweep`, the picture read at (world `turntableSweep`).xy + 0.5.
  const core::Mat4* turntableSweep = nullptr;
  // The opening cinematic's particles of shots 13 and 36 (`0x2A2EF0`), drawn as sparks in the scene: depth tested against the cars and not written (`PassKind::Sparks`). Null for every other frame.
  const std::vector<view::CinematicParticle>* cinematicParticles = nullptr;
  // Whether this frame carries the ray-tracing record (K9): the one decision of the scene's load (`chooseRayTracing`, rt_frame.h), the same options the scene's `StagedScene` / `Executor::enableRayTracing` was given. Off (the default,
  // and every menu, title and cinematic frame) means no record; `Settings::rayShadows` and `rayReflections` are not read here.
  RtOptions rayTracing;
  // The scene's ray-tracing state (RT2, `RtSceneState`): the load's occluder and course kind, and the race's fixed sun, which the first frame that has one writes. Null with ray tracing off; with shadows on it is required.
  RtSceneState* rayTracingState = nullptr;
  // The storage of an earlier stream the frame is built into (null: a stream that allocates what it needs). Only the capacity of its vectors is taken, each one emptied: the frame holds no byte of the old stream, so the
  // result is the one a fresh stream gives (`hashCommandStream` equal), without the allocation and the page faults of a stream's vectors (the menus' floor alone was 1.3 MB a picture before K10 made it static meshes). It is left as an empty stream; a
  // frame that fails after the check has taken its capacity too. The character's vectors are not taken: `recycleCharacterTick` hands those back to the tick.
  CommandStream* spare = nullptr;
};

struct FrameResult {
  CommandStream stream;
  FrameHistory history;  // the history to pass to the next call
};

// Fails, saying what is wrong, for facts or a layer over their capacity, an alpha outside 0..1, a camera without a projection, a settings size of zero,
// a course block or a car model the scene does not hold, and a level-of-detail part a car model lacks.
core::Outcome<FrameResult> buildFrame(const FrameInputs& inputs, const FrameHistory& history, const Settings& settings, const Scene& scene);

// `buildFrame` takes the tick's table, ranges, parts and matrices into the stream (`FrameInputs::character`). Gives them back: `previous` is the stream of the frame before, whose frame is drawn, so its character
// vectors (and their storage) are free; they are swapped into `tick`, which the poser refills without allocating (D894). The tick's draws are not taken by the frame and stay. Call it after the frame is built, before
// `previous` is replaced.
void recycleCharacterTick(CharacterTick& tick, CommandStream& previous);

}  // namespace kamata::render
