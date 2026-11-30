// The cars a picture wider than the game's 4:3 shows past the window's sides (D77, playtest 2.1): `sim::carCull` keeps the game's decision and notes a car only the left or right side hid, the facts carry
// its span (`view::CarFacts`), and `view::carDrawn` with the renderer's `horizontalWidening` decides. Made-up boxes and matrices; no disc.
#include <array>
#include <cmath>
#include <cstdint>

#include "check.h"
#include "core/vec4.h"
#include "render/frontend/projection.h"
#include "sim/car_cull.h"
#include "view/view_facts.h"

int g_failures = 0;

using namespace kamata;

namespace {

// With the identity matrices a model unit is 16 world units (`kPositionScale`) and a world unit 16 window units (`kFixedPointScale`): a box at x is at 256 x in the window's units. The window is x 108 to 148 and
// y 121 to 135 in model units; z is the depth.
const core::Mat4 kIdentity = core::identity();
constexpr float kFocal = 1.0f;

sim::LodRow row() {
  sim::LodRow r;
  r.level = {10.0f, 20.0f, 30.0f, 0.0f};
  r.cullDistance = 100.0f;
  return r;
}

sim::CarCull cullOf(float x0, float x1, float y0, float y1, float z0, float z1, float depth) {
  const sim::CarBounds bounds{{x0, x1}, {y0, y1}, {z0, z1}};
  return sim::carCull({0.0f, 0.0f, depth, 1.0f}, kIdentity, bounds, kIdentity, kIdentity, kFocal, row());
}

std::array<std::int32_t, 4> corner(std::int32_t x, std::int32_t y, std::int32_t z) { return {x, y, z, 16}; }

}  // namespace

int main() {
  // The game's decision is unchanged: a box inside the window is drawn at its depth's level and is not side-hidden.
  {
    const sim::CarCull in = cullOf(120.0f, 130.0f, 125.0f, 130.0f, 1.0f, 2.0f, 15.0f);
    CHECK(in.drawn && in.level == 1 && in.depth == 15.0f && !in.sideHidden);
  }
  // Just past the right side (x 150 to 152): hidden in 4:3 (depth 1.0 for the trails, as the game gives it), side-hidden with its span and level for a wider picture.
  {
    const sim::CarCull past = cullOf(150.0f, 152.0f, 125.0f, 130.0f, 1.0f, 2.0f, 15.0f);
    CHECK(!past.drawn && past.depth == 1.0f && !past.tooFar);
    CHECK(past.sideHidden && past.frontLeft == 150 * 256 && past.frontRight == 152 * 256 && past.sideLevel == 1);
    view::CarFacts car;
    car.sideHidden = true;
    car.spanLeft = sim::windowHalfWidths(past.frontLeft);
    car.spanRight = sim::windowHalfWidths(past.frontRight);
    const float wide = render::horizontalWidening(16.0f / 9.0f);
    CHECK(std::fabs(car.spanLeft - 1.1f) < 1e-6f);   // (150 x 256 - 0x8000) / 0x1400
    CHECK(view::carDrawn(car, wide) && !view::carDrawn(car, 1.0f) && view::carMayBeDrawn(car));
    CHECK(!view::carDrawn(car, render::horizontalWidening(4.0f / 3.0f)));   // a 4:3 output is the game's picture, to within its 597 columns
    car.spanLeft = sim::windowHalfWidths(2 * 0x8000 - past.frontRight);   // the left side, mirrored: the same answers
    car.spanRight = sim::windowHalfWidths(2 * 0x8000 - past.frontLeft);
    CHECK(view::carDrawn(car, wide) && !view::carDrawn(car, 1.0f));
    car.spanLeft = -wide - 0.5f;   // farther out than the wider picture: still hidden
    car.spanRight = -wide - 0.1f;
    CHECK(!view::carDrawn(car, wide));
  }
  // Past the right side and past the cull distance: the game's result (too far is not reached: the window hides it first), and not side-hidden, since no picture draws it.
  {
    const sim::CarCull far = cullOf(150.0f, 152.0f, 125.0f, 130.0f, 1.0f, 2.0f, 150.0f);
    CHECK(!far.drawn && !far.sideHidden);
  }
  // Hidden by the top side as well as the right one, or with every corner behind the eye: not side-hidden.
  {
    const sim::CarCull above = cullOf(150.0f, 152.0f, 100.0f, 110.0f, 1.0f, 2.0f, 15.0f);
    CHECK(!above.drawn && !above.sideHidden);
    const sim::CarCull behind = cullOf(150.0f, 152.0f, 125.0f, 130.0f, -2.0f, -1.0f, 15.0f);
    CHECK(!behind.drawn && !behind.sideHidden);
  }
  // The span is over the corners in front of the eye only: a corner behind it counts as outside every side, whatever its x.
  {
    std::array<std::array<std::int32_t, 4>, 8> corners{};
    for (std::size_t i = 0; i < corners.size(); ++i) corners[i] = corner(0x9500 + static_cast<std::int32_t>(i), 0x8000, 10);
    corners[3] = corner(0x8000, 0x8000, -5);   // behind the eye, in the middle of the window
    CHECK(sim::boxIsHidden(corners));
    const auto span = sim::sideOnlyHidden(corners);
    CHECK(span.has_value() && span->left == 0x9500 && span->right == 0x9507);
  }
  // The widening: 1 for an output no wider than the game's picture, the aspect over the game's for a wider one; the window's edges are exactly -1 and 1.
  CHECK(render::horizontalWidening(1.0f) == 1.0f && render::horizontalWidening(render::kReferenceAspect) == 1.0f);
  CHECK(std::fabs(render::horizontalWidening(16.0f / 9.0f) - (16.0f / 9.0f) / (597.0f / 448.0f)) < 1e-6f);
  CHECK(sim::windowHalfWidths(sim::kWindowLeft) == -1.0f && sim::windowHalfWidths(sim::kWindowRight) == 1.0f);
  // The game's set is the default: a car that is visible is drawn at every width, one that is neither visible nor side-hidden at none.
  {
    view::CarFacts shown;
    shown.visible = true;
    view::CarFacts gone;
    CHECK(view::carDrawn(shown, 1.0f) && view::carDrawn(shown, 3.0f) && !view::carDrawn(gone, 3.0f) && !view::carMayBeDrawn(gone));
  }
  return g_failures == 0 ? 0 : 1;
}
