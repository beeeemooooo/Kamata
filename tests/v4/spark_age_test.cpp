// The sparks of a burst at an age (src/view/effects/spark_age.h, docs/behaviour/render-sparks.md 3). What each test protects is stated at it. The expected values are worked here from the game's rules
// (0x2A2EF0), not from the code under test: the launch is replayed by the launch kernels (proved against the oracle's slots in V1), the rest by hand.
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "check.h"
#include "view/effects/spark_age.h"

using namespace kamata::view;
using kamata::core::Vec4;

int g_failures = 0;

namespace {

// The game's words (the data section's: 65535, 131070, 0.3; gravity 0.09, the floor -1.3, the focal 530) and a burst that goes along z.
constexpr EffectConstants kConstants = {.launch = {.sidewaysDivisor = 65535.0f, .verticalDivisor = 131070.0f, .verticalOffset = 0.3f}, .gravity = 0.09f, .velocityFloor = -1.3f, .referenceFocal = 530.0f};

SparkBurstFact burstAt(std::uint32_t age) { return {.age = age, .origin = {100.0f, 20.0f, -50.0f, 1.0f}, .direction = {0.0f, 0.0f, 1.0f, 0.0f}, .libraryRandomBefore = 4321}; }

bool same(const Vec4& a, const Vec4& b) { return std::memcmp(&a, &b, sizeof(Vec4)) == 0; }

// The places equal member by member (a Spark has padding after its life byte, which a byte comparison would read).
bool samePlaces(const SparkPlaces& a, const SparkPlaces& b) {
  for (std::size_t i = 0; i < kSparkPlaces; ++i) {
    const Spark& x = a.spark[i];
    const Spark& y = b.spark[i];
    if (a.state[i] != b.state[i] || !same(x.position, y.position) || !same(x.velocity, y.velocity) || !same(x.pathNear, y.pathNear) || !same(x.pathFar, y.pathFar) || x.life != y.life) return false;
  }
  return true;
}

int liveCount(const SparkPlaces& places) {
  int count = 0;
  for (const PlaceState state : places.state) count += state == PlaceState::Live ? 1 : 0;
  return count;
}

// Age 0 is the burst's launch: the 72 sparks of the launch kernels from the event's generator state, in the places 0 to 71, and nothing else.
void testAgeZeroIsTheLaunch() {
  const SparkPlaces places = ageBurst(burstAt(0), kConstants);
  kamata::core::LibraryRandomStream random{4321};
  bool all = true;
  for (std::size_t i = 0; i < static_cast<std::size_t>(kSparksPerBurst); ++i) {
    const Vec4 start = sparkStart(burstAt(0).origin, random);
    const SparkLaunch launch = launchSpark(start, burstAt(0).direction, kConstants.launch, random);
    random = launch.random;
    all = all && places.state[i] == PlaceState::Live && same(places.spark[i].position, launch.spark.position) && same(places.spark[i].velocity, launch.spark.velocity) &&
          same(places.spark[i].pathNear, launch.spark.pathNear) && same(places.spark[i].pathFar, launch.spark.pathFar) && places.spark[i].life == launch.spark.life;
  }
  CHECK(all);
  for (std::size_t i = kSparksPerBurst; i < kSparkPlaces; ++i) CHECK(places.state[i] == PlaceState::Free);
}

// The first frame's ageing of a spark that lives on: the far end moves by the velocity (the frame is odd, so the other points stay), the brightness falls by 8 (to the floor 0x10) and gravity
// pulls the velocity's y. A spark that dies is free. The second frame's shifts the path (position to the near point, the near to the far) before the far end moves again.
void testOneAndTwoFramesOfAgeing() {
  const SparkPlaces launch = ageBurst(burstAt(0), kConstants);
  const SparkPlaces one = ageBurst(burstAt(1), kConstants);
  const SparkPlaces two = ageBurst(burstAt(2), kConstants);
  int lived = 0;
  for (std::size_t i = 0; i < static_cast<std::size_t>(kSparksPerBurst); ++i) {
    if (one.state[i] != PlaceState::Live) continue;
    ++lived;
    const Spark& before = launch.spark[i];
    const Spark& after = one.spark[i];
    CHECK(same(after.position, before.position) && same(after.pathNear, before.pathNear));
    CHECK(same(after.pathFar, kamata::core::offsetPoint(before.pathFar, before.velocity)));
    CHECK(after.velocity.y == before.velocity.y + kConstants.gravity && after.velocity.x == before.velocity.x);
    const int fallen = static_cast<int>(before.life) - 8;
    CHECK(after.life == (fallen >= 0x10 ? fallen : 0x10) || after.life == 0x80 - 8);   // 0x80 less the fall: it threw a spark, and is bright again before its fall
    if (two.state[i] == PlaceState::Live && one.spark[i].life != 0x80 - 8) {
      CHECK(same(two.spark[i].position, after.pathNear) && same(two.spark[i].pathNear, after.pathFar));
      CHECK(same(two.spark[i].pathFar, kamata::core::offsetPoint(after.pathFar, after.velocity)));
    }
  }
  CHECK(lived > 60 && lived <= 72);   // a death is 1200 in 32768 a spark and frame
}

// A spark never falls below the brightness floor, and the life is the slot's: from the age 59 on (the sixtieth draw of the original's slot) nothing is drawn.
void testFloorAndLife() {
  for (std::uint32_t age = 0; age < 59; ++age) {
    const SparkPlaces places = ageBurst(burstAt(age), kConstants);
    for (std::size_t i = 0; i < kSparkPlaces; ++i) {
      if (places.state[i] != PlaceState::Free) CHECK(places.spark[i].life >= 0x10);
    }
  }
  for (const std::uint32_t age : {59u, 60u, 200u}) CHECK(liveCount(ageBurst(burstAt(age), kConstants)) == 0);
  const SparkPlaces late = ageBurst(burstAt(40), kConstants);
  int floored = 0;
  for (std::size_t i = 0; i < kSparkPlaces; ++i) floored += late.state[i] == PlaceState::Live && late.spark[i].life == 0x10 ? 1 : 0;
  CHECK(floored > 0);   // a spark launched at most 0x9F is at the floor after 18 frames: some of the survivors of 40 are
}

// Deaths (3.7 in 100 a spark and frame) and spawns (a quarter of the live sparks a frame, at most four, in the places above the 72 from the highest down); the count never rises past the places.
void testDeathsAndSpawns() {
  int mostAlive = 0;
  bool spawned = false, highestFirst = true;
  for (std::uint32_t age = 0; age < 59; ++age) {
    const SparkPlaces places = ageBurst(burstAt(age), kConstants);
    const int alive = liveCount(places);
    if (alive > mostAlive) mostAlive = alive;
    for (std::size_t i = kSparksPerBurst; i < kSparkPlaces; ++i) spawned = spawned || places.state[i] != PlaceState::Free;
    if (age == 20) {   // a spark spawned into the highest free place first (0x2A2E50 looks from the top)
      for (std::size_t i = kSparkPlaces; i-- > kSparksPerBurst;) {
        if (places.state[i] == PlaceState::Free) continue;
        highestFirst = highestFirst && i == kSparkPlaces - 1;
        break;
      }
    }
    if (age >= 46) CHECK(alive <= static_cast<int>(kSparkPlaces));
  }
  CHECK(spawned);          // a live spark throws another with the chance 8192 in 32768 a frame
  CHECK(highestFirst);
  CHECK(mostAlive <= static_cast<int>(kSparkPlaces));
  // The spawns stop at the frame 46 and the deaths go on: the survivors at 58 are fewer than at 40.
  CHECK(liveCount(ageBurst(burstAt(58), kConstants)) < liveCount(ageBurst(burstAt(40), kConstants)));
  CHECK(liveCount(ageBurst(burstAt(30), kConstants)) > static_cast<int>(kSparksPerBurst));   // and until then the spawns outnumber the deaths
}

// A spawned spark is launched from its parent's far end, with its y velocity above the floor (the game's -1.3: the highest a secondary goes up).
void testSpawnedVelocityFloor() {
  for (std::uint32_t age = 1; age < 59; ++age) {
    const SparkPlaces places = ageBurst(burstAt(age), kConstants);
    for (std::size_t i = kSparksPerBurst; i < kSparkPlaces; ++i) {
      if (places.state[i] != PlaceState::Free) CHECK(places.spark[i].velocity.y >= kConstants.velocityFloor);
    }
  }
}

// The picture is a function of the burst and its age and of nothing else: the same call twice, and an older age's result does not depend on having asked for a younger one.
void testPurity() {
  const SparkPlaces a = ageBurst(burstAt(30), kConstants);
  (void)ageBurst(burstAt(10), kConstants);
  const SparkPlaces b = ageBurst(burstAt(30), kConstants);
  CHECK(samePlaces(a, b));
  SparkBurstFact other = burstAt(30);
  other.libraryRandomBefore += 1;
  const SparkPlaces c = ageBurst(other, kConstants);
  CHECK(!samePlaces(a, c));   // another generator state gives another burst
}

}  // namespace

int main() {
  testAgeZeroIsTheLaunch();
  testOneAndTwoFramesOfAgeing();
  testFloorAndLife();
  testDeathsAndSpawns();
  testSpawnedVelocityFloor();
  testPurity();
  if (g_failures != 0) {
    std::printf("spark_age_unit: %d failures\n", g_failures);
    return 1;
  }
  std::printf("spark_age_unit: ok\n");
  return 0;
}
