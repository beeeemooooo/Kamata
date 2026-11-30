// The frame of a car's shadow (src/sim/shadow_frame.h, the car pass 0x201540's matrix at the draw record's +0x50; docs/behaviour/car-draw-passes.md 4.4): a level car's is not turned and lies
// 0.27 x 16 below the wheels' centres' ride height; one side's suspensions further down turn it about z, the front pair's turn it about x, each by minus the angle the travels make over the
// wheels' spacing; the drop follows the rear pair; the classes above 0xF and class 0xE drop it further. The picture it makes is checked by the owner's replay and PARK TOWN against the oracle
// (BASELINES "K8 playtest 6").
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/shadow_frame.h"

int g_failures = 0;

namespace {

using namespace kamata::sim;

float atanOf(std::int32_t index) { return std::atan(static_cast<float>(index) / 16383.0f); }

const ShadowFrameConstants kWords = {0.03f, 0.13f, 0.05f, 0.7f};   // the executable's (0x33280C, 0x332810, 0x332814, 0x332834)
constexpr float kScale = 16.0f;                                     // GameConstants::positionScale

ShadowFrame frameOf(const Wheels& wheels, const WheelBodies& bodies, std::uint32_t carClass, float groundHeight = 0.5f) {
  return shadowFrame(wheels, bodies, carClass, groundHeight, kWords, kScale, atanOf);
}

bool near(float a, float b) { return std::fabs(a - b) < 2e-4f; }

// A car 1.6 wide and 2.5 long: wheels 0 and 1 the front pair, 0 and 2 the left side.
struct Car {
  Wheels wheels{};
  WheelBodies bodies{};
};

Car carWithTravels(float t0, float t1, float t2, float t3) {
  Car car;
  const float x[4] = {-0.8f, 0.8f, -0.8f, 0.8f}, z[4] = {1.2f, 1.2f, -1.3f, -1.3f}, t[4] = {t0, t1, t2, t3};
  for (std::size_t w = 0; w < 4; ++w) {
    car.wheels[w].anchor = {x[w], 0.2f + t[w], z[w], 1.0f};
    car.wheels[w].suspension.travel = t[w];
    car.bodies[w].mount = {x[w], 0.2f + 0.01f * static_cast<float>(w), z[w], 1.0f};   // each wheel's own: only wheel 0's may reach the drop
  }
  return car;
}

void aLevelCarIsNotTurned() {
  const Car car = carWithTravels(0.1f, 0.1f, 0.1f, 0.1f);
  const ShadowFrame frame = frameOf(car.wheels, car.bodies, 3);
  CHECK(frame.roll == 0.0f && frame.pitch == 0.0f);
  CHECK(near(frame.drop, (0.1f + 0.2f - 0.03f) * 16.0f));   // the rear pair's travel and wheel 0's mount, less 0.03, in the mesh's units
}

void oneSideDownTurnsAboutZ() {
  const Car car = carWithTravels(0.2f, 0.1f, 0.2f, 0.1f);   // the left side's suspensions further out
  const ShadowFrame frame = frameOf(car.wheels, car.bodies, 3);
  CHECK(near(frame.roll, -std::atan(0.1f / 1.6f)));
  CHECK(frame.pitch == 0.0f);
  CHECK(near(frame.drop, (0.15f + 0.2f - 0.03f) * 16.0f));
  const ShadowFrame other = frameOf(carWithTravels(0.1f, 0.2f, 0.1f, 0.2f).wheels, car.bodies, 3);
  CHECK(near(other.roll, -frame.roll));   // the other side: the other way
}

void theFrontPairDownTurnsAboutX() {
  const Car car = carWithTravels(0.25f, 0.25f, 0.05f, 0.05f);
  const ShadowFrame frame = frameOf(car.wheels, car.bodies, 3);
  CHECK(frame.roll == 0.0f);
  CHECK(near(frame.pitch, -std::atan(0.2f / 2.5f)));
  CHECK(near(frame.drop, (0.05f + 0.2f - 0.03f) * 16.0f));   // the rear pair alone sets the drop
}

void theClassesDropIt() {
  const Car car = carWithTravels(0.1f, 0.1f, 0.1f, 0.1f);
  const float base = frameOf(car.wheels, car.bodies, 0xF).drop;
  CHECK(near(frameOf(car.wheels, car.bodies, 0x10).drop, base - 16.0f * 0.13f));
  CHECK(near(frameOf(car.wheels, car.bodies, 0xE).drop, base - 16.0f * 0.05f));
  CHECK(frameOf(car.wheels, car.bodies, 0xD).drop == base);
  CHECK(frameOf(car.wheels, car.bodies, 0xFFFFFFFFu).drop == base);   // the game's class test is signed: a negative word is no class above 0xF
}

void theDepthIsTheGroundHeightAndTheWord() {
  const Car car = carWithTravels(0.1f, 0.1f, 0.1f, 0.1f);
  const ShadowFrame frame = frameOf(car.wheels, car.bodies, 3, 0.6f);
  CHECK(near(frame.depth, 0.6f + 0.7f));
  CHECK(near(frame.endDrop, (0.6f + 0.7f) * 16.0f));   // 0x223E98's 16, not the position scale's word
  CHECK(frameOf(car.wheels, car.bodies, 3, -0.7f).depth <= 0.0f);   // the draw casts no shadow then
}

}  // namespace

int main() {
  aLevelCarIsNotTurned();
  oneSideDownTurnsAboutZ();
  theFrontPairDownTurnsAboutX();
  theClassesDropIt();
  theDepthIsTheGroundHeightAndTheWord();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("shadow frame: all checks passed\n");
  return 0;
}
