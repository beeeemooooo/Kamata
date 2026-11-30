#include "view/effects/spark_age.h"

namespace kamata::view {

namespace {

constexpr std::uint32_t kSlotLife = 60;               // the draw that makes a slot's frame counter 60 frees the slot and draws nothing
constexpr std::uint32_t kLastSpawnFrame = 0x2E;       // a spark spawns another only while the slot's frame counter is below this
constexpr std::uint32_t kSpawnBelow = 0x2000;         // the chance of a spawn: a 15-bit draw below this
constexpr std::uint32_t kDeathBelow = 0x4B0;          // the chance of a death (the burst's class of slot): a 15-bit draw below this
constexpr int kSpawnsPerFrame = 4;
constexpr int kBrightnessStep = 8;
constexpr int kBrightnessFloor = 0x10;
constexpr std::uint8_t kSpawnBrightness = 0x80;       // a spark that spawned another is set to this before its own fall
constexpr std::uint32_t kDrawMask = 0x7FFF;

// The ageing of one slot over the frames of its life: the places, the count of sparks alive (the original's byte +2 of the slot) and the private generator.
struct Slot {
  SparkPlaces places;
  std::int32_t alive = 0;
  core::LibraryRandomStream random;
};

std::uint32_t draw15(Slot& slot) { return slot.random.value() & kDrawMask; }

// The highest place that is free (0x2A2E50), none when all are taken.
bool findFreePlace(const Slot& slot, std::size_t& found) {
  for (std::size_t i = kSparkPlaces; i-- > 0;) {
    if (slot.places.state[i] == PlaceState::Free) {
      found = i;
      return true;
    }
  }
  return false;
}

// The spawn of the draw: a spark that is alive may throw another from the far end of its path, along its own velocity with y turned (a bounce). The new spark is launched by the burst's own kernel;
// its y velocity is held above the floor, and the parent is made bright again.
void spawnFrom(Slot& slot, std::size_t parent, const EffectConstants& constants, int& spawned) {
  std::size_t place = 0;
  if (!findFreePlace(slot, place)) return;
  Spark& from = slot.places.spark[parent];
  const core::Vec4 direction = core::normalize({from.velocity.x, -from.velocity.y, from.velocity.z, from.velocity.w});
  SparkLaunch launch = launchSpark(from.pathFar, direction, constants.launch, slot.random);
  slot.random = launch.random;
  if (launch.spark.velocity.y < constants.velocityFloor) launch.spark.velocity.y = constants.velocityFloor;
  slot.places.spark[place] = launch.spark;
  slot.places.state[place] = PlaceState::New;
  ++slot.alive;
  ++spawned;
  from.life = kSpawnBrightness;
}

// The ageing of a live spark after its draw: the path moves (the far end every frame, the others every second frame of the slot), the brightness falls to its floor, gravity pulls, and it may die.
void ageSpark(Slot& slot, std::size_t index, std::uint32_t frame, const EffectConstants& constants) {
  Spark& spark = slot.places.spark[index];
  if ((frame & 1u) == 0) {
    spark.position = spark.pathNear;
    spark.pathNear = spark.pathFar;
  }
  spark.pathFar = core::offsetPoint(spark.pathFar, spark.velocity);
  const int fallen = static_cast<int>(spark.life) - kBrightnessStep;
  spark.life = static_cast<std::uint8_t>(fallen >= kBrightnessFloor ? fallen : kBrightnessFloor);
  spark.velocity.y = spark.velocity.y + constants.gravity;
  if (draw15(slot) < kDeathBelow) {
    slot.places.state[index] = PlaceState::Free;
    --slot.alive;
  }
}

// One draw of the slot (frame `frame`, from 1), the ageing part: the places in order, a new one becoming live without being aged.
void ageFrame(Slot& slot, std::uint32_t frame, const EffectConstants& constants) {
  int spawned = 0;
  for (std::size_t i = 0; i < kSparkPlaces; ++i) {
    PlaceState& state = slot.places.state[i];
    if (state == PlaceState::Free) continue;
    if (state == PlaceState::New) {
      state = PlaceState::Live;
      continue;
    }
    if (spawned < kSpawnsPerFrame && draw15(slot) < kSpawnBelow && frame < kLastSpawnFrame && slot.alive < static_cast<std::int32_t>(kSparkPlaces)) spawnFrom(slot, i, constants, spawned);
    ageSpark(slot, i, frame, constants);
  }
}

}  // namespace

SparkPlaces ageBurst(const SparkBurstFact& burst, const EffectConstants& constants) {
  if (burst.age + 1 >= kSlotLife) return SparkPlaces{};
  Slot slot{};
  core::LibraryRandomStream launchRandom{burst.libraryRandomBefore};
  for (std::size_t i = 0; i < static_cast<std::size_t>(kSparksPerBurst); ++i) {
    const core::Vec4 start = sparkStart(burst.origin, launchRandom);
    const SparkLaunch launch = launchSpark(start, burst.direction, constants.launch, launchRandom);
    launchRandom = launch.random;
    slot.places.spark[i] = launch.spark;
    slot.places.state[i] = PlaceState::Live;
    ++slot.alive;
  }
  slot.random = launchRandom;
  for (std::uint32_t frame = 1; frame <= burst.age; ++frame) ageFrame(slot, frame, constants);
  return slot.places;
}

}  // namespace kamata::view
