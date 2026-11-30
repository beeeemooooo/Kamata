// The particle, excursion and pulse-target kernels of src/sim and the sparks' launch kernels of src/view/effects (they use the C library generator of core/library_random.h): hand-worked values and the branches. The comparison with the game's own
// code is the V0 test (tests/v1/v0_ports.cpp) and the lockstep; these run without the game.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>

#include "check.h"
#include "sim/course.h"
#include "sim/dump_timer.h"
#include "sim/excursion.h"
#include "sim/particle.h"
#include "sim/pulse_target.h"
#include "sim/events.h"
#include "sim/spark_burst_log.h"
#include "sim/spark_trigger.h"
#include "v1/spark_slots.h"
#include "view/effects/spark_launch.h"

using namespace kamata::sim;
using namespace kamata::view;
using namespace kamata::v1;

int g_failures = 0;

namespace {

void testRings() {
  CHECK(nextSlot(0, kSmallRingSize) == 1 && nextSlot(510, kSmallRingSize) == 511 && nextSlot(511, kSmallRingSize) == 0);
  CHECK(nextSlot(-1, kSmallRingSize) == 0 && nextSlot(-5, kSmallRingSize) == -4);  // the remainder keeps a negative slot where it is
  CHECK(nextSlot(0, kLargeRingSize) == 1 && nextSlot(382, kLargeRingSize) == 383 && nextSlot(383, kLargeRingSize) == 0);
  CHECK(ringDifference(10, 4, 100) == 6 && ringDifference(4, 10, 100) == -6);
  CHECK(ringDifference(95, 5, 100) == -10 && ringDifference(5, 95, 100) == 10 && ringDifference(60, 10, 100) == 50);
  CHECK(ringDifference(61, 10, 100) == -49);
}

void testColour() {
  const TintRow row{256, 128, -256};
  const TintRow car{255, 255, 255};
  const auto colour = particleColour(row, car);
  CHECK(colour[0] == 255 && colour[1] == 127 && colour[2] == static_cast<std::uint8_t>(static_cast<std::uint32_t>(-256 * 255) >> 8));
}

WheelParticleInputs wheelInputs() {
  WheelParticleInputs in{};
  in.frameWord = 0;
  in.wheel = 2;
  in.anchor = {1.0f, 2.0f, 3.0f, 1.0f};
  in.lift = 0.5f;
  in.axis = {0.0f, 0.0f, 2.0f, 0.0f};
  in.scatter = 0.5f;
  for (auto& row : in.tint.byKind) row = {256, 256, 256};
  in.tint.car = {16, 32, 64};
  in.random = {1u, 65536.0f};
  in.slots = {510, 382};
  return in;
}

void testWheelParticle() {
  WheelParticleInputs in = wheelInputs();
  in.frameWord = 1;  // the wheel's parity differs: nothing happens and nothing is drawn
  ParticleSpawn out = spawnWheelParticle(in);
  CHECK(!out.spawned && out.random.state == in.random.state && out.slots.smallRing == 510);
  in.frameWord = 0;
  out = spawnWheelParticle(in);
  CHECK(out.spawned);
  RandomStream mirror = in.random;
  const float draw = mirror.fraction();
  const float size = (draw * draw + draw * draw) + 1.0f;
  CHECK(out.particle.remaining == size && out.particle.duration == size);
  CHECK((size < 2.0f) == (out.ring == ParticleRing::Small));
  CHECK(out.ring == ParticleRing::Small ? out.slots.smallRing == 511 && out.slot == 510 : out.slots.largeRing == 383 && out.slot == 382);
  CHECK(out.particle.position.x == 1.0f && out.particle.position.y == 2.5f && out.particle.position.z == 3.0f);
  CHECK(out.particle.kind == 0 && out.particle.phase == 0);
  CHECK(out.particle.colour[0] == 16 && out.particle.colour[1] == 32 && out.particle.colour[2] == 64);  // 256 * v >> 8
  // the kind: the contact word, then the burst
  in.contact = true;
  CHECK(spawnWheelParticle(in).particle.kind == 1);
  in.burst = true;
  CHECK(spawnWheelParticle(in).particle.kind == 3);
  // the draws: size, three for the velocity, four spins and the life, nine in all
  RandomStream nine = in.random;
  for (int i = 0; i < 9; ++i) nine.value();
  CHECK(out.random.state == nine.state);
  CHECK(out.particle.size >= 20.0f && out.particle.size < 30.0f);
  for (const std::int16_t spin : out.particle.spin) CHECK(spin >= -0x20 && spin < 0x20);
  // the large ring
  in.random = {0xFFFF0000u, 65536.0f};
  int large = 0;
  for (std::uint32_t state = 1; state < 40; ++state) {
    in.random.state = state * 0x01010101u;
    const ParticleSpawn s = spawnWheelParticle(in);
    CHECK(s.ring == (s.particle.remaining < 2.0f ? ParticleRing::Small : ParticleRing::Large));
    large += s.ring == ParticleRing::Large;
  }
  CHECK(large > 0 && large < 39);
}

void testBodyParticle() {
  BodyParticleInputs in{};
  in.selector = -2;
  in.spot = {1.0f, 2.0f, 3.0f, 1.0f};
  in.sizeScale = 0.5f;
  in.depthScale = 2.0f;
  for (auto& row : in.tint.byKind) row = {256, 256, 256};
  in.tint.car = {1, 2, 3};
  in.random = {7u, 65536.0f};
  in.smallSlot = 511;
  const BodyParticleSpawn out = spawnBodyParticle(in);
  CHECK(out.slot == 511 && out.smallSlot == 0);
  CHECK(out.particle.position.x == -1.0f && out.particle.position.y == 2.0f);  // mirrored
  CHECK(out.particle.velocity.w == 1.0f && out.particle.velocity.z <= -4.0f && out.particle.velocity.z > -7.0f);
  CHECK(out.particle.kind == 2 && out.particle.phase == 2 && out.particle.size == 8.0f);
  CHECK(out.particle.colour[0] == 1 && out.particle.colour[1] == 2 && out.particle.colour[2] == 3);
  RandomStream nine = in.random;
  for (int i = 0; i < 9; ++i) nine.value();
  CHECK(out.random.state == nine.state);  // five fractions and four spins
  in.selector = 2;
  CHECK(spawnBodyParticle(in).particle.position.x == 1.0f);
}

void testBodyBurst() {
  const BodyBurst none = bodyBurst({0, 0, 0, 0});
  CHECK(none.count == 0);
  const BodyBurst two = bodyBurst({3, 0, -1, 0});
  CHECK(two.count == 10 && two.selectors[0] == 3 && two.selectors[4] == 3 && two.selectors[5] == -1 && two.selectors[9] == -1);
  CHECK(bodyBurst({1, 2, 3, 4}).count == 20);
}

void testDumpTimer() {
  DumpTimerInputs in{};
  in.timeStep = 0.5f;
  in.releaseBelow = 0.3f;
  in.classValue = 1.0f;
  in.particlesAllowed = true;
  // the clutch held: the timer starts from zero when negative, charges by the time step and stops at 2
  in.clutch = 0.9f;
  in.timer = -3.0f;
  DumpTimerResult r = stepDumpTimer(in);
  CHECK(r.timer == 0.5f && r.strength == 0 && !r.throwParticles);
  in.timer = 1.9f;
  CHECK(stepDumpTimer(in).timer == 2.0f);
  // the clutch let go with the timer full: the dump, a negative timer that counts up by the time step and throws particles
  in.clutch = 0.1f;
  in.timer = 2.0f;
  r = stepDumpTimer(in);
  CHECK(r.timer == -1.0f + 0.5f && r.throwParticles);
  CHECK(r.strength == 0xFF - 0x7F);  // ((1 - 0.3) * 2) * 127 = 177, clamped to 127
  in.classValue = 0.4f;
  r = stepDumpTimer(in);
  CHECK(r.strength == 0xFF - static_cast<int>(((0.4f - 0.3f) + (0.4f - 0.3f)) * 127.0f));
  in.classValue = 0.1f;  // below the release point: the size is negative and clamps to 0
  CHECK(stepDumpTimer(in).strength == 0xFF);
  // a negative timer keeps counting up, without particles when the car throws none
  in.timer = -1.0f;
  in.particlesAllowed = false;
  r = stepDumpTimer(in);
  CHECK(r.timer == -0.5f && !r.throwParticles && r.strength == 0);
  // a clutch of exactly one half does not charge
  in.clutch = 0.5f;
  in.timer = 1.0f;
  CHECK(stepDumpTimer(in).timer == 1.0f);
}

void testExcursion() {
  ExcursionInputs in{};
  in.progress = 0.25f;
  in.duration = 1.0f;
  in.amount = 2.0f;
  in.total = 10.0f;
  in.timeStep = 0.125f;
  in.nodeGap = 3;  // the default course runs backwards: before the target while the gap is positive
  in.speed = 50.0f;
  in.speedFloor = 40.0f;
  in.rearWheelAtLimit = {true, false};
  ExcursionResult r = stepExcursion(in);
  CHECK(r.value == 2.0f * (0.25f / 0.5f) && r.progress == 0.375f && !r.finished && r.total == 10.0f);
  CHECK(r.throwFromRearWheel[0] && !r.throwFromRearWheel[1]);
  // the falling half
  in.progress = 0.75f;
  r = stepExcursion(in);
  CHECK(r.value == 2.0f - 2.0f * ((0.75f - 0.5f) / 0.5f));
  // under the speed floor nothing is thrown
  in.speed = 10.0f;
  CHECK(!stepExcursion(in).throwFromRearWheel[0]);
  // the duration used up: finished, the value goes into the total and reads zero
  in.progress = 0.9375f;
  r = stepExcursion(in);
  CHECK(r.finished && r.value == 0.0f && r.total == 10.0f + (2.0f - 2.0f * ((0.9375f - 0.5f) / 0.5f)));
  // the car past its target node (in either direction of the course) ends it too
  in.progress = 0.25f;
  in.nodeGap = 0;
  CHECK(stepExcursion(in).finished);
  in.ascending = true;  // driving up the node numbers the car is before its target while its node is under the target's
  in.nodeGap = -1;
  CHECK(!stepExcursion(in).finished);
  in.nodeGap = 1;
  CHECK(stepExcursion(in).finished);
}

void testPulseTarget() {
  PulseTargetInputs in{};
  in.driverMode = 1;
  in.carClass = 3;
  in.leftTurn = -0.5f;
  in.rightTurn = -0.25f;
  in.latchOn = -0.6f;
  in.latchOff = 0.2f;
  in.targetFree = 10.0f;
  in.targetLatched = 20.0f;
  in.random = {1u, 65536.0f};
  // the total -0.75 is under the threshold -0.6: the latch sets and the latched target is chosen
  PulseTargetResult r = choosePulseTarget(in);
  CHECK(r.action == PulseTargetAction::SetTarget && r.latch == 1 && r.target == 20.0f && r.random.state == 1u);
  // a negative total keeps a set latch; a small positive one under latchOff keeps it, above clears it
  in.latch = 1;
  in.leftTurn = -0.1f;
  in.rightTurn = 0.0f;
  CHECK(choosePulseTarget(in).latch == 1);
  in.leftTurn = 0.1f;
  CHECK(choosePulseTarget(in).latch == 1);
  in.leftTurn = 0.3f;
  r = choosePulseTarget(in);
  CHECK(r.latch == 0 && r.target == 10.0f);
  // a clear latch and a negative total that is not under the threshold stay clear
  in.latch = 0;
  in.leftTurn = -0.3f;
  r = choosePulseTarget(in);
  CHECK(r.latch == 0 && r.target == 10.0f);
  // nothing acts unless the mode is 1 and nothing is planned or blocked
  in.driverMode = 2;
  CHECK(choosePulseTarget(in).action == PulseTargetAction::None);
  in.driverMode = 1;
  in.planned = 1;
  CHECK(choosePulseTarget(in).action == PulseTargetAction::None);
  in.planned = 0;
  in.blocked = 1;
  CHECK(choosePulseTarget(in).action == PulseTargetAction::None);
  // the special class and variant draw a number and, under a quarter, throw the bursts; they never set the target
  in.blocked = 0;
  in.carClass = kVariantClass;
  in.variant = kBurstVariant;
  int bursts = 0, nones = 0;
  for (std::uint32_t state = 0; state < 200; ++state) {
    in.random.state = state * 2654435761u;
    r = choosePulseTarget(in);
    CHECK(r.action != PulseTargetAction::SetTarget && r.random.state != in.random.state);
    (r.action == PulseTargetAction::SpawnBursts ? bursts : nones)++;
  }
  CHECK(bursts > 20 && nones > 100);
  in.variant = 0;  // another variant of the class takes the turn logic
  CHECK(choosePulseTarget(in).action == PulseTargetAction::SetTarget);
}

void testSparks() {
  // the C library's generator: 12345 first, then the low 31 bits of the next state (the top bit of 0xD3DC167E is dropped)
  CHECK(kamata::core::nextLibraryRandom(0).state == 0x3039u && kamata::core::nextLibraryRandom(0).value == 12345u);
  CHECK(kamata::core::nextLibraryRandom(0x3039u).state == 0xD3DC167Eu && kamata::core::nextLibraryRandom(0x3039u).value == 0x53DC167Eu);
  kamata::core::LibraryRandomStream stream{0};
  CHECK(stream.value() == 12345u && stream.value() == 0x53DC167Eu && stream.state == 0xD3DC167Eu);

  // one spark from the draws 12345, 5758, 10207, 7212 and 5877 (the low 15 bits of the first five of state 0)
  const SparkConstants constants{65535.0f, 131070.0f, 0.3f};
  const kamata::core::Vec4 origin{1.0f, 2.0f, 3.0f, 9.0f}, direction{0.0f, 0.0f, 1.0f, 0.0f};
  SparkLaunch launch = launchSpark(origin, direction, constants, kamata::core::LibraryRandomStream{0});
  Spark spark = launch.spark;
  const float scale = 7212.0f * (1.0f / 4096.0f);
  const float vx = (0.0f + (12345.0f / 65535.0f - 0.25f)) * scale;
  const float vy = (0.0f + (5758.0f / 131070.0f - 0.3f)) * scale;
  const float vz = (1.0f + (10207.0f / 65535.0f - 0.25f)) * scale;
  CHECK(spark.position.x == 1.0f && spark.position.y == 2.0f && spark.position.z == 3.0f && spark.position.w == 1.0f);
  CHECK(spark.velocity.x == vx && spark.velocity.y == vy && spark.velocity.z == vz && spark.velocity.w == 0.0f);
  CHECK(spark.pathNear.x == 1.0f + vx && spark.pathNear.y == 2.0f + vy && spark.pathNear.z == 3.0f + vz && spark.pathNear.w == 1.0f);
  CHECK(spark.pathFar.x == (1.0f + vx) + vx && spark.pathFar.y == (2.0f + vy) + vy && spark.pathFar.z == (3.0f + vz) + vz && spark.pathFar.w == 1.0f);
  CHECK(spark.life == 0x20 + (5877 & 0x7F));
  CHECK(launch.random.state == 0x0DAA96F5u);  // five draws taken

  // a velocity that is above zero in y is negated, after the draw is added and before the scale
  const kamata::core::Vec4 upward{0.0f, 5.0f, 0.0f, 0.0f};
  launch = launchSpark(origin, upward, constants, kamata::core::LibraryRandomStream{0});
  CHECK(launch.spark.velocity.y == -(5.0f + (5758.0f / 131070.0f - 0.3f)) * scale);

  // where a spark of a burst starts: the origin moved by two draws (x, then z), up to 4 either way; y and w stay
  kamata::core::LibraryRandomStream jitter{0};
  const kamata::core::Vec4 start = sparkStart(origin, jitter);
  CHECK(start.x == (1.0f + 12345.0f * (1.0f / 4096.0f)) - 4.0f && start.z == (3.0f + 5758.0f * (1.0f / 4096.0f)) - 4.0f);
  CHECK(start.y == 2.0f && start.w == 9.0f);
  CHECK(jitter.state == kamata::core::nextLibraryRandom(kamata::core::nextLibraryRandom(0).state).state);
}

// The test layer's spark stages over the slot records (v1/spark_slots.h): the free slot, the burst and one spark; and the simulation's event put into a slot.
void testSparkStage() {
  std::array<std::unique_ptr<SparkSlot>, static_cast<std::size_t>(kSparkSlotCount)> table;
  for (auto& slot : table) {
    slot = std::make_unique<SparkSlot>();
    std::memset(slot.get(), 0xAB, sizeof(SparkSlot));
    slot->inUse = 1;
  }
  const auto slotAt = [&table](std::int32_t slot) -> SparkSlot& { return *table[static_cast<std::size_t>(slot)]; };

  // the first free slot of eight
  table[3]->inUse = 0;
  table[5]->inUse = 0;
  CHECK(findFreeSparkSlot(slotAt) == 3);
  table[3]->inUse = 255;
  CHECK(findFreeSparkSlot(slotAt) == 5);
  table[5]->inUse = 7;
  table[7]->inUse = 0;
  CHECK(findFreeSparkSlot(slotAt) == 7);
  table[7]->inUse = 1;
  CHECK(!findFreeSparkSlot(slotAt));

  const SparkConstants constants{65535.0f, 131070.0f, 0.3f};
  const kamata::core::Vec4 origin{1.0f, 2.0f, 3.0f, 9.0f};
  kamata::core::Vec4 direction{0.0f, 0.0f, 4.0f, 0.0f};

  // all eight taken: nothing changes, not the direction either
  {
    kamata::core::Vec4 start = origin;
    kamata::core::LibraryRandomStream random{0};
    CHECK(!burstIntoFreeSparkSlot(slotAt, start, direction, constants, random));
    CHECK(random.state == 0 && direction.z == 4.0f && table[0]->launched == 0xAB);
  }

  // a burst into slot 5: taken, the direction normalised in place, 72 sparks (7 draws each), the rest of the places not launched
  table[5]->inUse = 0;
  kamata::core::Vec4 start = origin;
  kamata::core::LibraryRandomStream random{0};
  CHECK(burstIntoFreeSparkSlot(slotAt, start, direction, constants, random) == 5);
  CHECK(direction.x == 0.0f && direction.z == 1.0f);
  CHECK(table[5]->inUse == 1 && table[5]->clearedOne == 0 && table[5]->clearedThree == 0 && table[5]->launched == 72);
  std::uint32_t state = 0;
  for (int i = 0; i < kSparksPerBurst * 7; ++i) state = kamata::core::nextLibraryRandom(state).state;
  CHECK(random.state == state);
  kamata::core::LibraryRandomStream replay{0};
  bool same = true;
  for (std::size_t i = 0; i < static_cast<std::size_t>(kSparksPerBurst); ++i) {
    const kamata::core::Vec4 begins = sparkStart(origin, replay);
    const SparkLaunch launch = launchSpark(begins, direction, constants, replay);
    replay = launch.random;
    same = same && std::memcmp(&table[5]->position[i], &launch.spark.position, sizeof(kamata::core::Vec4)) == 0 &&
           std::memcmp(&table[5]->velocity[i], &launch.spark.velocity, sizeof(kamata::core::Vec4)) == 0 &&
           std::memcmp(&table[5]->pathNear[i], &launch.spark.pathNear, sizeof(kamata::core::Vec4)) == 0 &&
           std::memcmp(&table[5]->pathFar[i], &launch.spark.pathFar, sizeof(kamata::core::Vec4)) == 0 && table[5]->life[i] == launch.spark.life &&
           table[5]->launchedFlag[i] == 1;
  }
  CHECK(same);
  bool cleared = true;
  for (std::size_t i = kSparksPerBurst; i < static_cast<std::size_t>(kSparkSlotRoom); ++i) cleared = cleared && table[5]->launchedFlag[i] == 0;
  CHECK(cleared);
  CHECK(table[4]->launched == 0xAB);  // the other slots are untouched

  // the origin and the direction the same vector: the origin is the normalised direction
  table[5]->inUse = 0;
  kamata::core::Vec4 both{0.0f, 0.0f, 4.0f, 0.0f};
  kamata::core::LibraryRandomStream sameRandom{0};
  burstIntoFreeSparkSlot(slotAt, both, both, constants, sameRandom);
  CHECK(table[5]->position[0].z == (1.0f + 5758.0f * (1.0f / 4096.0f)) - 4.0f);

  // one spark into place 80: the count goes on, the byte stored wraps and the result does not
  table[2]->launched = 255;
  kamata::core::LibraryRandomStream one{0};
  const std::uint32_t count = launchIntoSlot(*table[2], 80, origin, direction, constants, one);
  const SparkLaunch launch = launchSpark(origin, direction, constants, kamata::core::LibraryRandomStream{0});
  CHECK(count == 256 && table[2]->launched == 0);
  CHECK(table[2]->life[80] == launch.spark.life && table[2]->launchedFlag[80] == 1 && one.state == launch.random.state);
  CHECK(std::memcmp(&table[2]->pathFar[80], &launch.spark.pathFar, sizeof(kamata::core::Vec4)) == 0);
}

// The event the simulation emits is what the picture needs (D450): a burst applied from the event (the generator's state before it, the normalised direction) fills a slot with
// the sparks the original's burst launches, and the burst's draws are the 504 the simulation advances its generator by.
static_assert(kSparkBurstDraws == kSparksPerBurst * 7, "the simulation advances the library generator by the draws of the view side's 72 launches");

void testSparkBurstEvent() {
  const SparkConstants constants{65535.0f, 131070.0f, 0.3f};
  const kamata::core::Vec4 origin{1.0f, 2.0f, 3.0f, 9.0f};
  kamata::core::Vec4 direction{3.0f, 0.0f, 4.0f, 0.0f};
  const std::uint32_t before = 0x1234u;

  std::array<std::unique_ptr<SparkSlot>, static_cast<std::size_t>(kSparkSlotCount)> original, applied;
  for (auto* table : {&original, &applied})
    for (auto& slot : *table) {
      slot = std::make_unique<SparkSlot>();
      std::memset(slot.get(), 0, sizeof(SparkSlot));
    }
  original[0]->inUse = applied[0]->inUse = 1;
  const auto originalAt = [&original](std::int32_t slot) -> SparkSlot& { return *original[static_cast<std::size_t>(slot)]; };
  const auto appliedAt = [&applied](std::int32_t slot) -> SparkSlot& { return *applied[static_cast<std::size_t>(slot)]; };

  kamata::core::LibraryRandomStream random{before};
  kamata::core::Vec4 start = origin, along = direction;
  CHECK(burstIntoFreeSparkSlot(originalAt, start, along, constants, random) == 1);
  const SparkBurstEvent event{4, origin, along, before};   // the direction the burst normalised
  CHECK(applySparkBurst(appliedAt, event, constants) == 1);
  CHECK(std::memcmp(original[1].get(), applied[1].get(), sizeof(SparkSlot)) == 0);

  std::uint32_t state = before;
  for (int draw = 0; draw < kSparkBurstDraws; ++draw) state = kamata::core::nextLibraryRandom(state).state;
  CHECK(state == random.state);   // the simulation's advance leaves the generator where the original's burst does

  for (auto& slot : applied) slot->inUse = 1;
  CHECK(!applySparkBurst(appliedAt, event, constants));   // all eight taken: nothing is applied, as the original refuses
}

// The log of the live bursts (D452, D453): a tick's bursts are appended, the ninth takes the place of the oldest, a burst goes when its age reaches 60, a fresh log is empty.
void testSparkBurstLog() {
  const auto burstOf = [](std::uint32_t car) { return SparkBurstEvent{car, {}, {}, car * 1000u}; };
  // The log counts its own ticks (the race's clock stands still in the demo and in a replay: playtest 5), so a tick is one step and the ages follow from the steps alone.
  const auto tickWith = [&](SparkBurstLog& log, std::initializer_list<std::uint32_t> cars) {
    Events events;
    for (const std::uint32_t car : cars) events.sparkBursts.push_back(burstOf(car));
    stepSparkLog(log, events);
  };
  const auto idleTo = [&](SparkBurstLog& log, std::uint32_t clock) {
    while (log.clock < clock) tickWith(log, {});
  };
  SparkBurstLog log;
  CHECK(log.count == 0 && log.clock == 0);
  tickWith(log, {});
  CHECK(log.count == 0 && log.clock == 1);
  tickWith(log, {3, 4});   // two bursts in one tick, in the order they were started
  CHECK(log.count == 2 && log.at(0).burst.car == 3 && log.at(1).burst.car == 4 && log.at(0).tick == 2 && log.at(1).burst.libraryRandomBefore == 4000u && log.ageOf(0) == 0);
  tickWith(log, {5});
  CHECK(log.count == 3 && log.at(2).burst.car == 5 && log.at(2).tick == 3 && log.ageOf(0) == 1 && log.ageOf(2) == 0);

  // the burst of tick 2 is alive at age 59 and gone at age 60; the one of tick 3 a tick later
  idleTo(log, 61);
  CHECK(log.count == 3 && log.ageOf(0) == 59);
  tickWith(log, {});
  CHECK(log.count == 1 && log.at(0).burst.car == 5);
  tickWith(log, {});
  CHECK(log.count == 0);

  // eight alive, a ninth takes the place of the oldest and the order stays oldest first (the ring has gone round once)
  SparkBurstLog full;
  for (std::uint32_t i = 0; i < 8; ++i) tickWith(full, {i});   // the bursts of ticks 1 to 8
  CHECK(full.count == 8 && full.at(0).burst.car == 0 && full.at(7).burst.car == 7);
  tickWith(full, {8});
  CHECK(full.count == 8 && full.at(0).burst.car == 1 && full.at(7).burst.car == 8);
  tickWith(full, {9, 10});
  CHECK(full.count == 8 && full.at(0).burst.car == 3 && full.at(7).burst.car == 10);
  idleTo(full, 63);   // the burst of car 3 (tick 4) is 59 ticks old
  CHECK(full.count == 8 && full.at(0).burst.car == 3);
  tickWith(full, {});
  CHECK(full.count == 7 && full.at(0).burst.car == 4);   // tick 4 reaches 60 ticks

  full = SparkBurstLog{};   // a new race
  CHECK(full.count == 0 && full.clock == 0);
}

}  // namespace

int main() {
  testRings();
  testColour();
  testWheelParticle();
  testBodyParticle();
  testBodyBurst();
  testDumpTimer();
  testExcursion();
  testPulseTarget();
  testSparks();
  testSparkStage();
  testSparkBurstEvent();
  testSparkBurstLog();
  std::printf(g_failures ? "%d check(s) failed\n" : "particle kernel tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
