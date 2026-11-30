// The contact kernels in src/sim (boundary_contact.h): when the wheel points are tested, which side a point went through and the
// response of the car. Hand-worked values; the comparison with the game's own code is the V0 test (tests/v1/v0_ports.cpp, cases in
// v0_cases/v0_case_vector.cpp) and the lockstep. These run without the game.
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/boundary_contact.h"

using namespace kamata::sim;
using kamata::core::Vec4;

int g_failures = 0;

namespace {

float arctangentTable(std::int32_t index) { return std::atan(static_cast<float>(index) / 16383.0f); }

bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

void testTested() {
  CHECK(contactsTested(0.0f, 1.0f));    // 3 < 1 is false
  CHECK(!contactsTested(0.0f, 5.0f));   // 3 < 5: not tested
  CHECK(contactsTested(2.9f, 0.0f));    // about 0.1 < 0 is false
  CHECK(contactsTested(4.0f, -2.0f));   // -1 < -2 is false
  CHECK(!contactsTested(4.0f, 0.0f));   // -1 < 0
  CHECK(contactsTested(std::nanf(""), 0.0f) && contactsTested(0.0f, std::nanf("")));  // a compare with a NaN is false
}

void testSide() {
  CHECK(contactSide(-1.0f, -2.0f) == ContactSide::Forward);  // the forward depth first
  CHECK(contactSide(1.0f, -2.0f) == ContactSide::Backward);
  CHECK(contactSide(0.0f, 0.0f) == ContactSide::None && contactSide(-0.0f, 1.0f) == ContactSide::None);
}

void testResponse() {
  // a normal along z: no pitch and no yaw, so both turns are the identity; the velocity (4, -3, 5) has its x damped by one half, its
  // y kept from going negative and its z set to the constant
  const Vec4 moved = pushOut({0.0f, 0.0f, 1.0f, 0.0f}, -2.0f, {1.0f, 1.0f, 1.0f, 0.0f});
  CHECK(moved.x == 1.0f && moved.y == 1.0f && moved.z == -1.0f);
  const Vec4 out = settleVelocity({0.0f, 0.0f, 1.0f, 0.0f}, {4.0f, -3.0f, 5.0f, 0.0f}, 0.5f, arctangentTable);
  CHECK(near(out.x, 2.0f) && near(out.y, 0.0f) && near(out.z, kContactSettle));
  // a positive y is kept
  const Vec4 up = settleVelocity({0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 3.0f, 0.0f, 0.0f}, 2.0f, arctangentTable);
  CHECK(near(up.y, 3.0f));
  // a normal along y: the turn into the surface's frame is a quarter turn about x (a pitch of a half pi)
  const Vec4 flat = settleVelocity({0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, 1.0f, arctangentTable);
  // the settled z of -8 is turned back out of the surface's frame: still of length 8, and nothing on x
  CHECK(near(flat.x, 0.0f) && std::fabs(flat.y * flat.y + flat.z * flat.z - 64.0f) < 1e-3f);
}

// the velocity is turned into a frame whose third axis is the normal and back, so whatever the normal's pitch and yaw the settled z of -8 is the velocity's
// component along the normal
void testSettledAlongTheNormal() {
  const Vec4 normals[3] = {{0.6f, 0.0f, 0.8f, 0.0f}, {0.0f, 0.6f, 0.8f, 0.0f}, {-0.36f, 0.48f, 0.8f, 0.0f}};
  for (const Vec4& normal : normals) {
    const Vec4 v = settleVelocity(normal, {1.0f, 2.0f, 3.0f, 0.0f}, 1.0f, arctangentTable);
    CHECK(std::fabs(v.x * normal.x + v.y * normal.y + v.z * normal.z - kContactSettle) < 1e-3f);
  }
}

}  // namespace

int main() {
  testTested();
  testSide();
  testResponse();
  testSettledAlongTheNormal();
  std::printf(g_failures ? "%d check(s) failed\n" : "boundary contact tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
