// The cars' colour table (src/sim/lamp_table.h, 0x228CF0) and the wheels' camber and aim (src/sim/wheel_aim.h, 0x201540): which status word goes to which block type, the halving of the
// ramp, the rear wheels' camber as it is, the front pair's through the orientation step, and the class from which a car has none. The comparison with the game's own draw record is
// the disc-gated lockstep (tests/v4/wheel_lockstep.cpp).
#include <cmath>
#include <cstdio>
#include <vector>

#include "check.h"
#include "sim/lamp_table.h"
#include "sim/wheel_aim.h"

int g_failures = 0;

namespace {

using namespace kamata::sim;

void eachTypeTakesItsWord() {
  PlayerStatus status{};
  status.slotFirst = 0x11;
  status.slotSecond = 0x22;
  status.slotThird = 0x33;
  status.slotFourth = 0x44;
  status.slotFifth = 0x55;
  status.slotSixth = 0x66;
  status.ramp = 0xC0;
  const LampTable table = lampTable(status);
  CHECK(table[0].red == 0x11 && table[0].green == 0x11 && table[0].blue == 0x11 && table[0].alpha == kLampOne);   // type 10: +0x08
  CHECK(table[1].red == 0x33 && table[2].red == 0x44 && table[3].red == 0x55 && table[4].red == 0x22);            // types 11 to 14: +0x18, +0x1C, +0x20, +0x0C
  CHECK(table[6].red == 0x66 && table[6].blue == 0x66);                                                         // type 16: +0x10
  CHECK(table[5].red == 0xFF && table[5].green == 0xFF && table[5].blue == 0xFF && table[5].alpha == 0x60);       // type 15: white, the ramp over two
  status.slotFirst = 0x1FF;                                                                                     // only the low byte is the colour
  CHECK(lampTable(status)[0].red == 0xFF);
}

void theRampIsHalvedTowardsZero() {
  PlayerStatus status{};
  status.ramp = 5;
  CHECK(lampTable(status)[5].alpha == 2);
  status.ramp = -3;   // -3 over two towards zero is -1: the byte 0xFF
  CHECK(lampTable(status)[5].alpha == 0xFF);
  status.ramp = 0;
  CHECK(lampTable(status)[5].alpha == 0);
}

const WheelAimConstants kConstants = {-0.0872665f, {-0.0523599f, 0.0523599f}, {0.0349066f, -0.0349066f}};
const OrientationLimits kLimits = {0.5f, 0.01f};

float atanOf(std::int32_t index) { return std::atan(static_cast<float>(index) / 16383.0f); }

void theRearWheelsTurnByTheirWordAsItIs() {
  const WheelAim left = wheelAim(kConstants, kLimits, 0, 2, 0.3f, atanOf), right = wheelAim(kConstants, kLimits, 0, 3, 0.3f, atanOf);
  CHECK(left.camber == kConstants.rearRoll[0] && right.camber == kConstants.rearRoll[1]);
  CHECK(left.yaw == 0.0f && right.yaw == 0.0f);   // a rear wheel is not steered, whatever its word says
}

void theFrontPairIsAimedByTheOrientationStep() {
  const WheelAim left = wheelAim(kConstants, kLimits, 0, 0, 0.2f, atanOf), right = wheelAim(kConstants, kLimits, 0, 1, -0.2f, atanOf);
  CHECK(std::fabs(left.yaw - 0.2f) < 5e-3f && std::fabs(right.yaw + 0.2f) < 5e-3f);
  CHECK(left.camber > 0.03f && left.camber < 0.06f && right.camber < -0.03f && right.camber > -0.07f);   // minus the roll the aim leaves, near the table's 3 degrees
  const WheelAim straight = wheelAim(kConstants, kLimits, 0, 0, 0.0f, atanOf);   // below the second limit nothing is aimed: the roll stays as it was
  CHECK(straight.yaw == 0.0f && straight.camber == 0.0f - kConstants.frontRoll[0]);
}

void aCarOfTheClassFromElevenHasNoCamber() {
  CHECK(wheelAim(kConstants, kLimits, kCamberBelowClass - 1, 2, 0.0f, atanOf).camber == kConstants.rearRoll[0]);
  CHECK(wheelAim(kConstants, kLimits, kCamberBelowClass, 2, 0.0f, atanOf).camber == 0.0f);
  CHECK(wheelAim(kConstants, kLimits, kCamberBelowClass, 0, 0.0f, atanOf).camber == 0.0f);
}

}  // namespace

int main() {
  eachTypeTakesItsWord();
  theRampIsHalvedTowardsZero();
  theRearWheelsTurnByTheirWordAsItIs();
  theFrontPairIsAimedByTheOrientationStep();
  aCarOfTheClassFromElevenHasNoCamber();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("lamp table and wheel aim tests passed\n");
  return 0;
}
