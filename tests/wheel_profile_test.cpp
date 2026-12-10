// The wheel bases' profiles without a device (src/host/wheel_profile.h): which base a vendor id and a name give,
// how the tuning is scaled to a weaker base and calmed for a gear or belt drive, the cap while the direction is not
// known, and the direction test's reading.
#include <cmath>
#include <cstdio>
#include <string_view>

#include "check.h"
#include "host/wheel_profile.h"

int g_failures = 0;

using namespace kamata;

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 1.0e-4f; }
bool labelled(const host::WheelProfile& p, std::string_view label) { return p.known && std::string_view(p.label) == label; }

void theTableKnowsTheCommonBases() {
  // The R5 keeps the ini's values and its measured sign.
  const host::WheelProfile r5 = host::wheelProfileOf(0x346E, 0, "MOZA R5 Base");
  CHECK(labelled(r5, "Moza R5") && r5.peakTorqueNm == 0.0f && r5.rotationDegrees == 0.0f && r5.sign == -1);
  CHECK(labelled(host::wheelProfileOf(0, 0, "MOZA R12 Base"), "Moza R12"));   // by name when the id is missing
  CHECK(host::wheelProfileOf(0x346E, 0, "MOZA R9 Base").sign == 0);           // only the R5 was measured

  const host::WheelProfile g29 = host::wheelProfileOf(0x046D, 0xC24F, "Logitech G29 Driving Force Racing Wheel");
  CHECK(g29.known && g29.drive == host::WheelDrive::Gear && g29.sign == 0 && g29.rotationDegrees == 900.0f);
  CHECK(host::wheelProfileOf(0x046D, 0, "Logitech G PRO Racing Wheel").drive == host::WheelDrive::DirectDrive);

  CHECK(labelled(host::wheelProfileOf(0x044F, 0, "Thrustmaster T300RS Racing wheel"), "Thrustmaster belt drive"));
  CHECK(host::wheelProfileOf(0x044F, 0, "T150 Racing Wheel").drive == host::WheelDrive::Gear);
  CHECK(labelled(host::wheelProfileOf(0x044F, 0, "Thrustmaster T818"), "Thrustmaster T818"));

  CHECK(labelled(host::wheelProfileOf(0x0EB7, 0, "FANATEC Podium Wheel Base DD2"), "Fanatec DD2"));
  CHECK(labelled(host::wheelProfileOf(0x0EB7, 0, "FANATEC CSL Elite Wheel Base"), "Fanatec CSL Elite"));
  CHECK(labelled(host::wheelProfileOf(0x0EB7, 0, "FANATEC CSL DD"), "Fanatec direct drive"));

  CHECK(labelled(host::wheelProfileOf(0x16D0, 0, "Simucube 2 Sport"), "Simucube 2 Sport"));
  CHECK(!host::wheelProfileOf(0x1234, 0, "Generic USB Joystick").known);
  CHECK(!host::wheelProfileOf(0x1234, 0, "").known);
}

void anUnknownBaseKeepsTheIni() {
  host::FfbTuning base;
  base.devicePeakTorqueNm = 7.0f;
  const host::FfbTuning f = host::tuningForWheel(base, host::WheelProfile{});
  CHECK(f.devicePeakTorqueNm == 7.0f && f.satNm == base.satNm && f.maxTorqueNm == base.maxTorqueNm);
  // The R5's profile changes nothing either.
  const host::FfbTuning r5 = host::tuningForWheel(base, host::wheelProfileOf(0x346E, 0, "MOZA R5 Base"));
  CHECK(r5.devicePeakTorqueNm == 7.0f && r5.satNm == base.satNm && r5.wheelRotationDegrees == base.wheelRotationDegrees);
}

void aWeakerBaseKeepsTheBalance() {
  const host::FfbTuning base;
  const host::WheelProfile g29 = host::wheelProfileOf(0x046D, 0, "Logitech G29");
  const host::FfbTuning f = host::tuningForWheel(base, g29);
  CHECK(f.devicePeakTorqueNm == g29.peakTorqueNm && f.maxTorqueNm <= f.devicePeakTorqueNm);
  // The SAT is the same share of the wheel's authority as on the reference base.
  CHECK(near(f.satNm / f.devicePeakTorqueNm, base.satNm / 5.0f));
  CHECK(near(f.springNm / f.devicePeakTorqueNm, base.springNm / 5.0f));
  // A gear drive: no engine sine, no added friction, a calmer road and constant.
  CHECK(f.engineNm == 0.0f && f.frictionNm == 0.0f && f.smoothingHz <= 20.0f && f.textureThreshold >= 0.25f);
  CHECK(f.wheelRotationDegrees == 900.0f);
}

void aStrongerBaseKeepsTheReferenceNm() {
  const host::FfbTuning base;
  const host::FfbTuning f = host::tuningForWheel(base, host::wheelProfileOf(0x0EB7, 0, "FANATEC Podium Wheel Base DD2"));
  CHECK(f.devicePeakTorqueNm == 25.0f && f.satNm == base.satNm && f.maxTorqueNm == base.maxTorqueNm);
}

void aBeltDropsTheAddedFriction() {
  const host::FfbTuning f = host::tuningForWheel(host::FfbTuning{}, host::wheelProfileOf(0x044F, 0, "Thrustmaster T300RS"));
  CHECK(f.frictionNm == 0.0f && f.smoothingHz <= 25.0f && f.engineNm > 0.0f);
}

void anUnknownDirectionIsGentle() {
  host::FfbTuning base;
  base.maxTorqueNm = 5.0f;
  CHECK(host::tuningForUnknownDirection(base).maxTorqueNm == host::kUnknownDirectionTorqueNm);
  base.maxTorqueNm = 0.5f;
  CHECK(host::tuningForUnknownDirection(base).maxTorqueNm == 0.5f);   // never raised
}

void theDirectionTestReadsBothPushes() {
  // The R5: a positive level moved the axis negative, a negative one positive.
  CHECK(host::directionSignFromTest(-4000, 3800, 1000, false) == -1);
  CHECK(host::directionSignFromTest(4000, -3800, 1000, false) == 1);
  CHECK(host::directionSignFromTest(4000, -3800, 1000, true) == -1);   // the steering invert flips it
  CHECK(host::directionSignFromTest(200, -150, 1000, false) == 0);     // held, or a base that did not move
  CHECK(host::directionSignFromTest(4000, -200, 1000, false) == 0);    // only one push moved it
  CHECK(host::directionSignFromTest(4000, 3000, 1000, false) == 0);    // both the same way: a hand, not the motor
}

}  // namespace

int main() {
  theTableKnowsTheCommonBases();
  anUnknownBaseKeepsTheIni();
  aWeakerBaseKeepsTheBalance();
  aStrongerBaseKeepsTheReferenceNm();
  aBeltDropsTheAddedFriction();
  anUnknownDirectionIsGentle();
  theDirectionTestReadsBothPushes();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("wheel_profile_unit: all checks passed\n");
  return 0;
}
