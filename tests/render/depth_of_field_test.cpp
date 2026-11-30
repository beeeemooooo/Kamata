// The depth of field's bands (src/render/frontend/depth_of_field.h, docs/behaviour/depth-of-field.md 3): the game's integer steps against the numbers its captures show (the far band of the r2b intro at GS field
// 3500, its near bands at fields 3500 and 3502, the r4 intro's near band at field 2517), the held and wrapped edge cases, the projection's ends, and the stream's record from the facts.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "check.h"
#include "render/frontend/depth_of_field.h"
#include "render/frontend/detail/dof_bands.h"

using namespace kamata::render;
using namespace kamata::render::detail;
namespace view = kamata::view;

namespace {

void theFarBandStepsDownByAThirdOfTheSpan() {
  // r2b, GS field 3500 (capture): Z0 0x48315 and a span of 151,701 give the sprites 0x48315, 0x3BD8E, 0x2F807 and 0x23280.
  const DofOps ops = farBand(0x48315, 0x48315 - 151701);
  CHECK(ops.count == 4);
  CHECK(ops.op[0].z == 0x48315 && ops.op[1].z == 0x3BD8E && ops.op[2].z == 0x2F807 && ops.op[3].z == 0x23280);
  CHECK(ops.op[0].alpha == 15 && ops.op[1].alpha == 31 && ops.op[2].alpha == 63 && ops.op[3].alpha == 127);
}

void aFarStepThatRunsOutIsHeldToOneAndEndsTheBand() {
  // A first step of 2 and a step of 3: the second is below 1, so it is held to 1 and takes the last band's alpha, and nothing follows.
  const DofOps ops = farBand(2, 2u - 9u);   // the unsigned difference is 9
  CHECK(ops.count == 2 && ops.op[0].z == 2 && ops.op[0].alpha == 15 && ops.op[1].z == 1 && ops.op[1].alpha == 127);
  // One that runs out on the last step stays on it.
  const DofOps last = farBand(6, 0);
  CHECK(last.count == 4 && last.op[2].z == 2 && last.op[3].z == 1 && last.op[3].alpha == 127);
}

void theNearBandStepsUpByAThirdOfTheSpan() {
  // r4, GS field 2517 (capture): from 0x390A3 by 0x201FB.
  const DofOps r4 = nearBand(0x390A3, 0x390A3 + 3 * 0x201FB);
  CHECK(r4.count == 4 && r4.op[0].z == 0x390A3 && r4.op[1].z == 0x5929E && r4.op[2].z == 0x79499 && r4.op[3].z == 0x99694);
  CHECK(r4.op[0].alpha == 15 && r4.op[3].alpha == 127);
  // r2b, field 3500: the end is held to 0xFFFFFF.
  const DofOps r2b = nearBand(0x2CC4AA, 0xFFFFFF);
  CHECK(r2b.count == 4 && r2b.op[0].z == 0x2CC4AA && r2b.op[1].z == 0x732DC6 && r2b.op[2].z == 0xB996E2 && r2b.op[3].z == 0xFFFFFE);
  // Field 3502: the last step is 0xFFFFFD.
  const DofOps r2b2 = nearBand(0x2D4D53, 0xFFFFFF);
  CHECK(r2b2.count == 4 && r2b2.op[3].z == 0xFFFFFD);
}

void aNearBandStopsAtTheFirstStepPastTheDepthBuffer() {
  CHECK(nearBand(0x1000000, 0xFFFFFF).count == 0);                 // a start past 24 bits has no band
  const DofOps ops = nearBand(0xF00000, 0xF00000 + 3 * 0x80000);   // 0xF00000, 0xF80000, 0x1000000: the third is out
  CHECK(ops.count == 2);                                           // the step that reaches 0x1000000 ends the bands: the second is the last
  CHECK(ops.op[0].z == 0xF00000 && ops.op[1].z == 0xF80000);
}

void theProjectionMapsItsPlanesToTheEndsOfTheBuffer() {
  const DofProjection p = dofProjection(10.0f, 65535.0f);
  const std::uint32_t atNear = dofDepthOf(p, 10.0f), atFar = dofDepthOf(p, 65535.0f);
  CHECK(atNear >= kDofZMax - 1u && atNear <= kDofZMax);
  CHECK(atFar <= 2);
  CHECK(dofDepthOf(p, -5.0f) == kDofZMax);   // behind the camera: a negative value has bits above the 24th
  CHECK(dofDepthOf(p, 0.0f) == kDofZMax);    // a start at the camera: infinity, held
}

view::CameraFacts cameraAt(float nearDistance, float farDistance) {
  view::CameraFacts camera;
  camera.nearDistance = nearDistance;
  camera.farDistance = farDistance;
  return camera;
}

float reversed(float distance, float nearPlane, float farPlane) { return (nearPlane * farPlane) / ((farPlane - nearPlane) * distance) - nearPlane / (farPlane - nearPlane); }

void theRecordIsTheBandsInTheRenderersDepth() {
  view::DepthOfFieldFacts facts;
  facts.roundTrips = 2;
  facts.projectionNear = 10.0f;
  facts.projectionFar = 65535.0f;
  facts.rect = {-16.0f, 400.0f, -16.0f, 100.0f};   // the near band only: from 400 to 300 away from the camera
  const view::CameraFacts camera = cameraAt(10.0f, 65535.0f);
  const DepthOfField dof = planDepthOfField(facts, camera).value;
  CHECK(dof.roundTrips == 2 && dof.farCount == 0 && dof.nearCount == 4);
  CHECK(std::fabs(dof.nearDepth[0] - reversed(400.0f, 10.0f, 65535.0f)) < 1e-4f * reversed(400.0f, 10.0f, 65535.0f));
  CHECK(dof.nearDepth[0] < dof.nearDepth[1] && dof.nearDepth[1] < dof.nearDepth[2] && dof.nearDepth[2] < dof.nearDepth[3]);   // nearer bands are larger in the reversed depth
  CHECK(dof.nearAlpha[0] == 15.0f / 128.0f && dof.nearAlpha[3] == 127.0f / 128.0f);
  // The fourth step is at the band's end (300 away), up to the truncation of the integer steps.
  CHECK(dof.nearDepth[3] > reversed(400.0f, 10.0f, 65535.0f) && dof.nearDepth[3] <= reversed(300.0f, 10.0f, 65535.0f) * 1.0001f);
  // The same distances against other planes of the camera: the renderer's depth follows its own planes, not the depth of field's.
  const DepthOfField other = planDepthOfField(facts, cameraAt(20.0f, 30000.0f)).value;
  CHECK(std::fabs(other.nearDepth[0] - reversed(400.0f, 20.0f, 30000.0f)) < 1e-4f * reversed(400.0f, 20.0f, 30000.0f));
}

void theFarBandIsAFarBand() {
  view::DepthOfFieldFacts facts;
  facts.roundTrips = 1;
  facts.projectionNear = 10.0f;
  facts.projectionFar = 65535.0f;
  facts.rect = {1000.0f, 0.0f, 3000.0f, 0.0f};   // the far band from 1000 to 4000 away
  const DepthOfField dof = planDepthOfField(facts, cameraAt(10.0f, 65535.0f)).value;
  CHECK(dof.farCount == 4 && dof.nearCount == 0);
  CHECK(dof.farDepth[0] > dof.farDepth[1] && dof.farDepth[1] > dof.farDepth[2] && dof.farDepth[2] > dof.farDepth[3]);   // farther bands are smaller
  CHECK(std::fabs(dof.farDepth[0] - reversed(1000.0f, 10.0f, 65535.0f)) < 1e-3f * reversed(1000.0f, 10.0f, 65535.0f));
  CHECK(dof.farAlpha[3] == 127.0f / 128.0f);
}

void noRoundTripsOrNoBandIsNoDepthOfField() {
  view::DepthOfFieldFacts facts;
  facts.projectionNear = 10.0f;
  facts.projectionFar = 65535.0f;
  facts.rect = {1000.0f, 400.0f, 3000.0f, 100.0f};
  const view::CameraFacts camera = cameraAt(10.0f, 65535.0f);
  CHECK(planDepthOfField(facts, camera).ok() && planDepthOfField(facts, camera).value.roundTrips == 0);   // no round trips
  facts.roundTrips = 2;
  facts.rect = {1000.0f, 400.0f, 0.0f, -5.0f};
  const DepthOfField none = planDepthOfField(facts, camera).value;
  CHECK(none.roundTrips == 0 && none.farCount == 0 && none.nearCount == 0);   // both lengths zero or less
  facts.rect = {1000.0f, 400.0f, 3000.0f, 100.0f};
  facts.projectionFar = 5.0f;   // planes the wrong way round: refused, naming them
  const auto refused = planDepthOfField(facts, camera);
  CHECK(!refused.ok() && refused.error.find("no usable planes") != std::string::npos);
  facts.projectionFar = 65535.0f;
  CHECK(!planDepthOfField(facts, cameraAt(0.0f, 100.0f)).ok());   // the camera's own planes are checked too
}

void aNearBandOverridesAFarBandInTheOrderTheGameMakesThem() {
  // Both bands on: the record keeps the far bands and the near bands apart (the shader applies far first, then near: the last passing band wins), as the stream's hash and the pass read them.
  view::DepthOfFieldFacts facts;
  facts.roundTrips = 2;
  facts.projectionNear = 10.0f;
  facts.projectionFar = 65535.0f;
  facts.rect = {1000.0f, 400.0f, 3000.0f, 100.0f};
  const DepthOfField dof = planDepthOfField(facts, cameraAt(10.0f, 65535.0f)).value;
  CHECK(dof.farCount == 4 && dof.nearCount == 4 && dof.nearDepth[0] > dof.farDepth[0]);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runDepthOfFieldUnit() {
  theFarBandStepsDownByAThirdOfTheSpan();
  aFarStepThatRunsOutIsHeldToOneAndEndsTheBand();
  theNearBandStepsUpByAThirdOfTheSpan();
  aNearBandStopsAtTheFirstStepPastTheDepthBuffer();
  theProjectionMapsItsPlanesToTheEndsOfTheBuffer();
  theRecordIsTheBandsInTheRenderersDepth();
  theFarBandIsAFarBand();
  noRoundTripsOrNoBandIsNoDepthOfField();
  aNearBandOverridesAFarBandInTheOrderTheGameMakesThem();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("depth of field: ok\n");
  return 0;
}
