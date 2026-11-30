#pragma once
// The anti-aliasing seam (K9 AA0, docs/K9_PLAN.md section 5): what the frame recorder calls in place of a pass of its own for the temporal resolve. The scene's targets go in
// (jittered colour, reversed-Z depth, motion vectors, the reactive mask, all of the render size, which is the output size in this cut) and the `TemporalFrame` carries the
// rest of what a temporal resolve needs; the resolved picture comes out (RGBA16F, display-encoded, not yet clamped). No graphics-API or vendor type appears here: a vendor's
// resolve (FSR 2, DLSS/DLAA) is an `rhi::TemporalUpscaler` made by the device, and `makeAntiAliasing` wraps it in the one pass the recorder calls.
//
// The conventions every implementation gets (they are the scene pass's, `scene.hlsl`, and `SceneTargets`):
//  - Colour is jittered by `FrameConstants::jitter` (clip units, before the divide by w; the frame's offset in pixels is jitter * size / 2, +x right, +y up in clip space).
//  - Depth is reversed-Z: 1 at the near plane, 0 at the far one.
//  - Motion vectors are RG16F in texture units (a fraction of the render size, UV space: +x right, +y down), and point from the surface now to where it was in the last
//    frame (previous minus current, unjittered). A pixel's last position is `uv + motion`. A vendor that wants pixels or the opposite sign gets `UpscaleInputs::motionScale`.
//  - The history may be used only when `plan.constants.historyValid` is 1 (a cut of the scene or the camera, a size change and the first frame make it 0): that is the reset.
//
// The plan stays `planTaa`'s for every implementation: it is what is hashed (V7), so the decisions about the history are the same whichever one records them.
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "core/status.h"
#include "render/frontend/settings.h"
#include "render/post/plan/taa_plan.h"
#include "render/targets/scene_targets.h"
#include "rhi/gpu.h"

namespace kamata::render {

// One frame's inputs to the resolve beyond the scene's targets.
struct TemporalFrame {
  TaaPlan plan;                                      // the hashed plan: the jitter, the history decision and the constants of the own TAA
  float deltaSeconds = 0.0f;                         // the time since this picture's last resolve, by the recorder's clock (0 for the first; in a deterministic run the recorder's fixed interval, the tick's share)
  core::Mat4 unjitteredViewProjection;               // the frame's (`FrameConstants`): what a vendor half derives its camera constants from (near, far and the vertical field of view are not in the stream)
  std::optional<float> exposure;                     // the scene's exposure, when it has one (the game has none: empty)
};

class AntiAliasingPass {
 public:
  virtual ~AntiAliasingPass() = default;
  AntiAliasingPass(const AntiAliasingPass&) = delete;
  AntiAliasingPass& operator=(const AntiAliasingPass&) = delete;

  // Appends the resolve of `frame` to `cl`, which is open and the caller's, after the scene's passes. Fails, touching nothing, for a frame this resolve cannot record (the own
  // TAA: a plan made for another size, a history texture index above 1, a history it has not written yet: start from a default `TaaHistory`). The caller adopts
  // `frame.plan.next` as its history only when the list is submitted.
  virtual core::Status record(rhi::CommandList& cl, const TemporalFrame& frame) = 0;
  // Makes the resolve's vendor context now, with a resolve of its own targets into its own output (a reset; nothing a picture shows) on `cl`, so that the first picture does not pay for it (a vendor's first
  // resolve costs 12 to 90 ms of CPU). A failure is latched as in `record` (`failed()`). The own TAA has no context: nothing to do.
  virtual void warm(rhi::CommandList&) {}
  // Whether `warm` would make a context now (a vendor resolve whose view holds none and has not failed). The own TAA: never.
  virtual bool coldContext() const { return false; }
  // The texture `record` of this plan writes: the resolved picture.
  virtual std::shared_ptr<rhi::Texture> resolved(const TaaPlan& plan) const = 0;
  // Every texture a resolved picture can be, for a pass that reads it later in the frame (`ComposePass`, made once over them). A pass with a single output returns it twice.
  virtual std::array<std::shared_ptr<rhi::Texture>, 2> pictures() const = 0;
  // True once a vendor resolve could not do its work (its context did not start or its dispatch failed): it then draws nothing (its output keeps the last picture) and says why in
  // `failureNote()`; the recorder falls back to the own TAA for good after the frame. The own TAA never fails this way.
  virtual bool failed() const { return false; }
  virtual const std::string& failureNote() const;

 protected:
  AntiAliasingPass() = default;
};

// The mode of a recorder whose caller must not depend on a player's choice: the deterministic run, the shots, the tools and the tests (PLAN 7.1: the own TAA, the one the hashes
// and the pictures are defined on).
constexpr AntiAliasing deterministicAa() { return AntiAliasing::Taa; }

// The resolve for `mode` (the recorder's effective one: a vendor mode only when its upscaler exists) over `targets`, whose textures are shared with it for its life; `upscaler` (borrowed:
// the device's, null for Taa) is shared by every recorder, and each pass names its own view in it. Throws rhi::Error for a device failure, and for an upscaler that refuses the size.
std::unique_ptr<AntiAliasingPass> makeAntiAliasing(rhi::Device& device, const SceneTargets& targets, AntiAliasing mode, rhi::TemporalUpscaler* upscaler);

}  // namespace kamata::render
