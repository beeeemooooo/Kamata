// The car contact kernel in src/sim (car_contact.h): the folded gap, the pair screening, the heights, a contact of two squares, and three
// cars (what the contact bits leak from one pair to the next). Hand-worked where the arithmetic is simple and qualitative where it
// is not (the response is the comparison with the game's code: the V0 test, tests/v1/v0_ports.cpp with its case in
// v0_cases/v0_case_vector.cpp, and the lockstep). These run without the game.
#include <array>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/car_body_record.h"
#include "sim/car_contact.h"
#include "sim/car_record.h"

using namespace kamata::sim;
using kamata::core::Mat4;
using kamata::core::Vec4;

int g_failures = 0;

namespace {

Mat4 translation(float x, float y, float z) { return {{Vec4{1, 0, 0, 0}, Vec4{0, 1, 0, 0}, Vec4{0, 0, 1, 0}, Vec4{x, y, z, 1}}}; }

// A car and its body, as the contact takes them.
struct TestCar {
  Car car{};
  CarBody body{};
};

// A car whose footprint is a square of half size `half` at (x, y, z), heading and drive heading zero, driving at `speed` along x.
TestCar car(std::int32_t id, float x, float y, float z, float half, float speed) {
  TestCar c{};
  c.car.carPosition = {x, y, z, 1.0f};
  c.car.velocity = {speed, 0.0f, 0.0f, 0.0f};
  c.car.positionBefore = {speed, 0.0f, 0.0f, 0.0f};
  c.car.lastVelocity = {speed, 0.0f, 0.0f, 1.0f};
  const Vec4 footprint[4] = {Vec4{-half, 0, half, 1}, Vec4{half, 0, half, 1}, Vec4{-half, 0, -half, 1}, Vec4{half, 0, -half, 1}};
  for (std::size_t i = 0; i < 4; ++i) c.body.footprint[i] = footprint[i];
  c.car.carMatrix = translation(x, y, z);
  c.car.frameRotation = translation(0.0f, 0.0f, 0.0f);
  c.body.carNumber = static_cast<std::uint32_t>(id);
  return c;
}

ContactConstants constants() { return {0.1f, 0.1f, 0.05f, -0.0f, {0.0001f, 0.0001f, -0.0f}}; }

// The first car and the cars listed after it (the list is [first, others...]), resolved from the place `start`.
struct Run {
  TestCar first;
  std::array<TestCar, 3> others;
  // whether a pair went through the passes and met: a car holds contact bits or the bit of the car it touched last
  bool touched() const {
    bool any = first.car.contacts != 0 || first.car.restart != 0;
    for (const TestCar& other : others) any = any || other.car.contacts != 0 || other.car.restart != 0;
    return any;
  }
};

Run resolve(const TestCar& a, std::initializer_list<TestCar> others, std::int32_t start = 0, std::int32_t modulus = 40) {
  Run run{};
  run.first = a;
  std::array<ContactParty<Car>, 3> sides{};
  std::array<ContactParty<Car>*, 4> listed{};
  std::size_t n = 1;
  for (const TestCar& other : others) {
    run.others[n - 1] = other;
    sides[n - 1] = {&run.others[n - 1].car, &run.others[n - 1].body};
    listed[n] = &sides[n - 1];
    ++n;
  }
  resolveCarContacts(ContactParty<Car>{&run.first.car, &run.first.body}, std::span<ContactParty<Car>* const>(listed.data(), n), start, constants(), modulus);
  return run;
}

void testFoldedGap() {
  using car_contact_detail::foldedGap;
  CHECK(foldedGap(5, 40) == 5 && foldedGap(25, 40) == -15 && foldedGap(-25, 40) == 15);
  CHECK(foldedGap(20, 40) == 20 && foldedGap(-20, 40) == -20);  // exactly half the ring stays
  CHECK(foldedGap(45, 40) == 5 && foldedGap(-65, 40) == 15);   // by the remainder first
  CHECK(foldedGap(850, 1700) == 850 && foldedGap(900, 1700) == -800);
}

void testScreening() {
  // far apart along the course (a gap of 850 on a ring of 1700): dropped, with the flags of the pair cleared
  TestCar a = car(0, 0, 0, 0, 1, 0), b = car(1, 0.5f, 0, 0, 1, 0);
  a.car.keyByRing = 0;
  b.car.keyByRing = 850;
  a.car.apart = 2;
  b.car.apart = 1;
  Run r = resolve(a, {b}, 0, 1700);
  CHECK(r.first.car.apart == 0 && r.others[0].car.apart == 0 && !r.touched());
  b.car.keyByRing = 3;
  b.car.apart = 0;
  // the values at +0x1CC more than 6 apart: dropped
  b.car.lateral = 7.0f;
  a.car.apart = 2;
  r = resolve(a, {b});
  CHECK(r.first.car.apart == 0 && !r.touched());
  // over 6 apart on the ground: dropped
  b.car.lateral = 0.0f;
  b.car.carPosition = {6.5f, 0.0f, 0.0f, 1.0f};
  b.car.carMatrix = translation(6.5f, 0.0f, 0.0f);
  r = resolve(a, {b});
  CHECK(!r.touched() && r.first.car.apart == 0);
}

void testHeights() {
  // the cars are one above the other by 3 (over the slack): the flag is set both ways and nothing else happens to them
  TestCar a = car(0, 0, 3.0f, 0, 1, 0), b = car(1, 0.5f, 0, 0, 1, 0);
  Run r = resolve(a, {b});
  CHECK((r.first.car.apart & 2u) != 0 && (r.others[0].car.apart & 1u) != 0);
  CHECK(r.first.car.carPosition.y == 3.0f && r.others[0].car.carPosition.y == 0.0f && !r.touched());
  // already flagged and 1 apart (under 2): the lower car is lowered until the heights differ by 2, and loses its vertical speed
  a.car.carPosition.y = 1.0f;
  a.car.carMatrix = translation(0.0f, 1.0f, 0.0f);
  a.car.apart = 2;
  a.car.velocity.y = 4.0f;
  b.car.velocity.y = 4.0f;
  r = resolve(a, {b});
  CHECK(r.others[0].car.carPosition.y == -1.0f && r.others[0].car.velocity.y == 0.0f && r.first.car.velocity.y == 4.0f);
  // the first car the lower one: it is lowered
  a.car.carPosition.y = -1.0f;
  a.car.carMatrix = translation(0.0f, -1.0f, 0.0f);
  r = resolve(a, {b});
  CHECK(r.first.car.carPosition.y == -2.0f && r.first.car.velocity.y == 0.0f && r.others[0].car.velocity.y == 4.0f);
}

void testContact() {
  // two squares of half size 1 whose centres are 1.5 apart along x, driving at each other: their footprints overlap, the second car's
  // corner paths cross an edge of the first, and the pair is resolved in both passes. The numbers are what the game's code gives (the V0
  // test proves the kernel equal to it); what is pinned here is the shape of the outcome, not a derivation.
  TestCar a = car(0, 0.0f, 0.0f, 0.0f, 1.0f, 3.0f), b = car(1, 1.5f, 0.0f, 0.0f, 1.0f, -3.0f);
  const Run r = resolve(a, {b});
  CHECK(r.touched());
  CHECK(r.first.car.carPosition.x == a.car.carPosition.x && r.others[0].car.carPosition.x != b.car.carPosition.x);  // the second car is moved, along x only
  CHECK(r.others[0].car.carPosition.y == b.car.carPosition.y && r.others[0].car.carPosition.z == b.car.carPosition.z);
  CHECK(r.first.car.contacts == 0x3 && r.others[0].car.contacts == 0x80);                        // corner bits of the first car, an edge bit of the second
  CHECK(r.first.car.restart == 2u && r.others[0].car.restart == 1u);                             // each keeps the bit of the other's id
  CHECK(r.first.car.impact > 0 && r.first.car.apart == 0 && r.others[0].car.apart == 0);         // the impact level, and the pair is not apart
  CHECK(r.first.car.velocity.x != a.car.velocity.x || r.others[0].car.velocity.x != b.car.velocity.x);  // the velocities changed
  // a car that already holds contacts keeps its velocity (its +0xE08 is not zero): only the other one changes
  a.car.contacts = 1;
  const Run held = resolve(a, {b});
  CHECK(held.first.car.velocity.x == a.car.velocity.x && held.first.car.contacts == (1u | r.first.car.contacts));
  // when the second car is against the course edge the push goes to the first car, and the second stays
  a.car.contacts = 0;
  b.car.againstEdge = 1;
  const Run walled = resolve(a, {b});
  CHECK(walled.others[0].car.carPosition.x == b.car.carPosition.x && walled.first.car.carPosition.x != a.car.carPosition.x);
}

void testThreeCars() {
  // The contact bits are cleared once per call, not per pair, so what one pair leaves in them reaches the next pair's cars.
  // From place 2 the walk asks the car at index 1 first (a contact, as above), then the first car (itself), then the car at index 2, which
  // is within range of the first and not touching it: after its passes it receives the second car's mask of the first pair.
  TestCar a = car(0, 0.0f, 0.0f, 0.0f, 1.0f, 3.0f), b = car(1, 1.5f, 0.0f, 0.0f, 1.0f, -3.0f), c = car(2, 4.5f, 0.0f, 0.0f, 1.0f, 0.0f);
  const Run r = resolve(a, {b, c}, 2);
  CHECK(r.touched());
  CHECK(r.others[0].car.contacts == 0x80 && r.others[1].car.contacts == 0x80);  // the third car holds the bit of a contact it was not in
  CHECK(r.first.car.contacts == 0x3);
}

}  // namespace

int main() {
  testFoldedGap();
  testScreening();
  testHeights();
  testContact();
  testThreeCars();
  std::printf(g_failures ? "%d check(s) failed\n" : "car contact tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
