#include "sim/bound_tree.h"

#include <cstddef>
#include <stdexcept>

#include "sim/bound_support.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"
#include "sim/update_stage.h"

namespace kamata::sim {

using bound::fail;

Car& BoundTree::carAt(std::uint32_t ref) { return bound::poolCar(state_, ref); }

const CarBody& BoundTree::bodyAt(std::uint32_t ref) const { return bound::poolBody(data_, ref); }

World BoundTree::world() const {
  const Race& race = state_.race;
  World world;
  world.timeStep = data_.constants.timeStep;
  world.carDrawDivisor = data_.constants.carDrawDivisor;
  world.gameMode = race.gameMode;
  world.courseSub = race.courseSub;
  world.frameCounter = race.frameCounter;
  world.worldCount = race.worldCount;
  world.raceMode = raceModeOf(race);
  world.lapThreshold = race.lapThreshold;
  world.leader = race.playerList[0];
  world.surfaceWord = race.surfaceWord;
  world.reverse = race.reverse;
  world.slipstreamStrength = race.slipstreamStrength;
  world.rubberBand = race.rubberBandSwitch != 0;
  world.nodeCount = course_.count();
  world.ring = course_.ring();
  return world;
}

float BoundTree::atanEntry(std::int32_t index) const { return bound::entry(data_.atanTable, static_cast<std::size_t>(index), "the arctangent table", "an index outside the table"); }

const CarSpec& BoundTree::specAt(std::uint32_t ref) const {
  if (!isSpecRef(ref)) fail("a ref", "names no specification");
  return specOf(data_, ref);
}

const EngineData& BoundTree::engineAt(std::uint32_t ref) const {
  if (!isSpecRef(ref) || partOfRef(ref) != SpecPart::Engine) fail("a ref", "names no engine data");
  return engineOf(data_, ref);
}

const Handling& BoundTree::handlingAt(std::uint32_t ref) const {
  if (!isSpecRef(ref) || partOfRef(ref) != SpecPart::Handling) fail("a ref", "names no handling record");
  return handlingOf(data_, ref);
}

void BoundTree::requireCarsFit(const char* function) const {
  if (!raceCountFits(state_.race)) fail(function, "more cars than the race's arrays hold");
}

void BoundTree::tick() {
  try {
    if (!stepUpdate(state_.race, *this)) fail("tick", "a list of cars is beyond its room");
  } catch (const std::out_of_range& outside) {  // a table of the stages asked for an entry it has not
    fail("tick", outside.what());
  }
}

}  // namespace kamata::sim
