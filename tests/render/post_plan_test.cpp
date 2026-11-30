// The temporal resolve's plan (src/render/post/plan/taa_plan.h): pure decisions from the frame's constants and the history. What each check protects is stated at it.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "render/frontend/projection.h"
#include "render/post/plan/taa_plan.h"

using namespace kamata::render;

namespace {

FrameConstants frameAt(std::uint32_t width, std::uint32_t height, std::uint32_t index, bool historyValid) {
  FrameConstants frame;
  frame.renderWidth = width;
  frame.renderHeight = height;
  frame.frameIndex = index;
  frame.historyValid = historyValid ? 1u : 0u;
  const Halton h = halton(index);
  // The frontend's own conversion (render-frontend.md 3): a sub-pixel offset in [-0.5, 0.5) pixels as a clip offset.
  frame.jitter.x = (h.x - 0.5f) * 2.0f / static_cast<float>(width);
  frame.jitter.y = (h.y - 0.5f) * 2.0f / static_cast<float>(height);
  return frame;
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runPostPlanUnit() {
  const TaaSettings settings;

  // A history that was never made is no history: the first frame is the picture as drawn, whatever the frame says, and the texture it writes is the one the
  // next frame reads.
  const TaaHistory none;
  const TaaPlan first = planTaa(frameAt(640, 360, 0, true), none, settings);
  CHECK(first.constants.historyValid == 0);
  CHECK(first.next.valid && first.next.width == 640 && first.next.height == 360);
  CHECK(first.next.resolved == 1 - first.constants.historyRead);

  // The following frame uses it and alternates: the texture written is never the one read, frame after frame.
  TaaHistory history = first.next;
  std::uint32_t previousWrite = 1 - first.constants.historyRead;
  for (std::uint32_t i = 1; i < 6; ++i) {
    const TaaPlan plan = planTaa(frameAt(640, 360, i, true), history, settings);
    CHECK(plan.constants.historyValid == 1);
    CHECK(plan.constants.historyRead == previousWrite);
    CHECK(plan.next.resolved == 1 - plan.constants.historyRead);
    previousWrite = plan.next.resolved;
    history = plan.next;
  }

  // A cut of the scene or the camera (the frame's flag, the frontend's) drops the history for that frame only: the next frame blends again.
  const TaaPlan cut = planTaa(frameAt(640, 360, 6, false), history, settings);
  CHECK(cut.constants.historyValid == 0 && cut.next.valid);
  CHECK(planTaa(frameAt(640, 360, 7, true), cut.next, settings).constants.historyValid == 1);

  // A frame that was built and not resolved (the frontend's vectors span one frame, so a picture two frames old would be misplaced) leaves no usable history.
  const TaaPlan skipped = planTaa(frameAt(640, 360, 9, true), cut.next, settings);  // `cut` resolved frame 6: frames 7 and 8 were not
  CHECK(skipped.constants.historyValid == 0 && skipped.next.frameIndex == 9);
  CHECK(planTaa(frameAt(640, 360, 7, true), cut.next, settings).constants.historyValid == 1);

  // A history that names a texture the pass does not have is not usable (it never indexes past the two).
  TaaHistory corrupt = cut.next;
  corrupt.resolved = 5;
  CHECK(planTaa(frameAt(640, 360, 7, true), corrupt, settings).constants.historyValid == 0);

  // A new render size (dynamic resolution, a resized window) is a history of another size: unusable, and the plan remembers the new size.
  const TaaPlan resized = planTaa(frameAt(1280, 720, 6, true), history, settings);
  CHECK(resized.constants.historyValid == 0 && resized.next.width == 1280 && resized.next.height == 720);

  // The jitter in pixels: x right as the clip's x, y down against the clip's y (up). Half a pixel right and up in clip units is half a pixel right and up in
  // pixels, which is a negative y.
  FrameConstants shifted = frameAt(100, 50, 0, true);
  shifted.jitter.x = 0.5f * 2.0f / 100.0f;
  shifted.jitter.y = 0.25f * 2.0f / 50.0f;
  const TaaPlan shiftedPlan = planTaa(shifted, none, settings);
  CHECK(shiftedPlan.constants.jitterX == 0.5f);
  CHECK(shiftedPlan.constants.jitterY == -0.25f);

  // Same inputs, same hash; a different jitter, history or setting is a different hash (a golden for the first frame of a 640 x 360 chain, equal on both compilers).
  const TaaPlan again = planTaa(frameAt(640, 360, 0, true), none, settings);
  CHECK(hashTaaConstants(again.constants) == hashTaaConstants(first.constants));
  CHECK(hashTaaConstants(planTaa(frameAt(640, 360, 1, true), none, settings).constants) != hashTaaConstants(first.constants));
  CHECK(hashTaaConstants(planTaa(frameAt(640, 360, 0, true), first.next, settings).constants) != hashTaaConstants(first.constants));
  TaaSettings other = settings;
  other.feedback = 0.8f;
  CHECK(hashTaaConstants(planTaa(frameAt(640, 360, 0, true), none, other).constants) != hashTaaConstants(first.constants));
  CHECK(hashTaaConstants(first.constants) == 0xd920fe333049efceull);

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("post_plan_unit: ok\n");
  return 0;
}
