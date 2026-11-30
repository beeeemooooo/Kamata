// The bound update tree and the course data it reads (src/sim/bound_tree.h, course_data.h): the root's order over a race, the functions
// bound so far, a refusal of a function (SimFault), and the course views. The comparison with the game's own code is the lockstep's second mode
// (tests/v1/sim_lockstep.cpp), which runs the unbound functions on the machine; here they are stubs that count their calls.
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "check.h"
#include "sim/bound_tree.h"
#include "sim/pad_slot.h"
#include "sim/car_particles.h"
#include "sim/particle_pool.h"
#include "sim/trail_fade_stage.h"

int g_failures = 0;

namespace {

using namespace kamata::sim;

struct Fixture {
  std::unique_ptr<SimState> state = std::make_unique<SimState>();
  std::unique_ptr<SimData> data = std::make_unique<SimData>();
  Events events;
  Fixture() {
    state->race.playerList[0] = state->race.playerList[1] = poolCarRef(0);  // the forces read the key of the two players' cars
    state->status[0].index = -1;  // the first slot ends the list of status slots
    data->course.ring = 100;
    data->atanTable.assign(16384, 0.0f);  // the arctangent table: the stages index it
    data->course.nodes.resize(1);  // one node: enough for the car functions that read a segment's record; a look-up on it finds no segment
    data->course.segments.resize(1);
    data->course.lanes.resize(1);
    data->course.flags.resize(1);
    for (CarBody& body : data->carBodies) {  // the car functions read the specification the bodies' refs name
      body.corneringTuning = body.spec = body.launchTuning = specRef(0);
      body.handling = specPartRef(specRef(0), SpecPart::Handling);
      body.engineData = specPartRef(specRef(0), SpecPart::Engine);
    }
    for (Car& car : state->cars) {
      car.roomLeft = 1000.0f;  // the edge contact tests nothing: the room beside the car is wider than its reach
    }
  }
};

void anEmptyRaceTicksThroughTheRoot() {
  Fixture w;
  BoundTree tree(*w.state, *w.data, w.events);
  tree.tick();
  CHECK(w.state->words.trailCounter == 1);  // no cars: only the status slots end in the fade, which counts the tick
}

void thePlayersAndComputersAreUpdatedInTheRootsOrder() {
  Fixture w;
  w.state->race.carCount = 3;
  w.state->race.playerCount = 1;
  w.state->race.computerCount = 2;
  for (std::uint32_t i = 0; i < 3; ++i) w.state->race.allCars[i] = poolCarRef(i);
  w.state->race.playerList[0] = poolCarRef(0);
  w.state->race.computerList[0] = poolCarRef(1);
  w.state->race.computerList[1] = poolCarRef(2);
  // three cars in the ring, whose contacts the bound function runs over the (empty) course data: only the ring's keys matter here
  for (std::uint32_t i = 0; i < 3; ++i) w.state->race.ringCars[i] = poolCarRef(i);
  w.state->cars[0].keyByRing = 10, w.state->cars[1].keyByRing = 20, w.state->cars[2].keyByRing = 30;
  w.state->race.gameMode = -1;  // the player's step does not run in a negative game mode (the bound functions of the step have their own tests)
  BoundTree tree(*w.state, *w.data, w.events);
  std::string refused;
  try {
    tree.tick();
  } catch (const SimFault& fault) {
    refused = fault.what();
  }
  if (!refused.empty()) std::printf("fault: [%s]\n", refused.c_str());
  CHECK(refused.empty());  // a course of one node is enough for the whole tick over three cars at the origin
  CHECK(w.state->words.trailCounter == 1);  // the status slots end the tick in the fade of the light trails
}

void aFunctionThatCannotGoOnRefusesWithAFault() {
  Fixture w;
  w.state->race.carCount = 2;
  w.state->race.allCars[0] = poolCarRef(0);
  w.state->race.allCars[1] = poolCarRef(0);  // a car listed twice: no neighbours
  BoundTree tree(*w.state, *w.data, w.events);
  bool refused = false;
  try {
    tree.tick();
  } catch (const SimFault& fault) {
    refused = std::string(fault.what()).find("neighboursOfAllCars") == 0;
  }
  CHECK(refused);
  w.state->race.allCars[1] = 99;  // a ref that names no car
  BoundTree again(*w.state, *w.data, w.events);
  refused = false;
  try {
    again.tick();
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
  w.state->race.carCount = 15;  // more cars than the race's arrays hold
  BoundTree beyond(*w.state, *w.data, w.events);
  refused = false;
  try {
    beyond.tick();
  } catch (const SimFault& fault) {
    refused = std::string(fault.what()).find("more cars") != std::string::npos;
  }
  CHECK(refused);
}

Course aCourse() {
  Course course;
  course.ring = 7;
  course.nodes.resize(2);
  course.segments.resize(2);
  course.lanes.resize(2);
  course.flags = {0x11u, 0x22u};
  course.nodes[1].point = {1.0f, 2.0f, 3.0f, 4.0f};
  course.nodes[1].lanePoints[0].offset = {1, -2, 3};
  course.nodes[1].lanePoints[5].offset = {-4, 5, -6};
  course.nodes[1].lanePoints[2].flags = 0x8000;
  course.segments[1] = {-5, 0.5f, 3.0f, 4.0f, 1.0f, 2.0f, 0.25f, 100.0f, 0.75f};
  course.lanes[1] = {{7, -8, 9}, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f};
  return course;
}

void theCourseViewsGiveEachStageItsType() {
  const Course course = aCourse();
  const CourseView view(course);
  CHECK(view.count() == 2 && view.ring() == 7);
  const SearchNode search = view.searchNode(1);
  CHECK(search.point.z == 3.0f && search.edgeFirst[1] == -2 && search.edgeSecond[2] == -6);  // the first and the sixth lane points are the edges
  CHECK(view.roadNode(1).lanePoints[2].flags == 0x8000 && view.start(1).w == 4.0f);
  const SegmentRecord record = view.segmentRecord(1);
  CHECK(record.angle == 0.25f && record.length == 100.0f && record.taper == 0.75f && record.leftWidth == 3.0f && record.rightRoom == 2.0f);
  CHECK(view.lengthWord(1) == -5 && view.roadAngle(1) == 0.5f);
  CHECK(view.nodeRoom(1).negative == 1.0f && view.nodeRoom(1).positive == 2.0f);
  CHECK(view.laneEntry(1).center == 0.4f && view.laneEntry(1).left == 0.5f && view.laneCenter(1) == 0.4f);
  CHECK(view.laneStep(1).angle == 0.1f && view.laneStep(1).base == 0.2f && view.laneStep(1).factor == 0.3f && view.laneStep(1).right == 0.6f);
  CHECK(view.laneShift(1).x == 7 && view.laneShift(1).y == -8 && view.laneRoom(1).positive == 0.6f);
  CHECK(view.flagWord(1) == 0x22u);
  bool threw = false;
  try {
    (void)view.start(2);
  } catch (const SimFault&) {
    threw = true;
  }
  CHECK(threw);  // a node outside the course is not read as whatever follows the table
}

void aCarsParticlesGoIntoTheirRingSlotsAndKeepTheWordsASpawnDoesNotWrite() {
  Car car{};
  car.wheels[2].contact = 1;
  car.localVelocity = {0.0f, 0.0f, 1.0f, 0.0f};
  ParticleTables tables;
  tables.wheelScatter = 0.5f;
  auto pool = std::make_unique<ParticlePool>();
  *pool = ParticlePool{};
  pool->small[0].alpha = 77;  // what the slot's last particle left: a spawn writes none of the alpha, the time at release, the texture offsets
  pool->small[0].atRelease = 5.0f;
  pool->small[0].texture = {1, 2, 3, 4};
  RandomStream random{12345u, 65536.0f};
  const CarBody body{};
  CarParticles particles(car, body, 3, 0u, tables, *pool);  // an even frame word: the wheels 0 and 2 spawn
  particles.spawnWheelParticle(2, false, random);
  const bool small = pool->cursors.smallRing == 1;
  const ParticleRecord& slot = small ? pool->small[0] : pool->large[0];
  CHECK(slot.owner == 3 && slot.kind == 1 && slot.remaining > 0.0f && slot.remaining == slot.duration);
  CHECK(pool->cursors.smallRing + pool->cursors.largeRing == 1 && random.state != 12345u);
  if (small) CHECK(slot.alpha == 77 && slot.atRelease == 5.0f && slot.texture[3] == 4);
  const std::uint32_t after = random.state;
  CarParticles odd(car, body, 3, 1u, tables, *pool);  // an odd one: the wheel 2 does not
  odd.spawnWheelParticle(2, false, random);
  CHECK(pool->cursors.smallRing + pool->cursors.largeRing == 1 && random.state == after);
  pool->cursors.smallRing = -1;  // a cursor outside its ring is refused, not written through
  bool refused = false;
  try {
    particleSlot(*pool, ParticleRing::Small, pool->cursors.smallRing);
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
}

void theSearchesRefuseACourseOfNoNodes() {
  Fixture w;
  w.data->course.nodes.clear();  // a course of no nodes: the original breaks on the division
  w.data->course.segments.clear();
  BoundTree tree(*w.state, *w.data, w.events);
  bool refused = false;
  try {
    tree.segmentChange(1);
  } catch (const SimFault& fault) {
    refused = std::string(fault.what()).find("no nodes") != std::string::npos;
  }
  CHECK(refused);
  refused = false;
  w.state->cars[0].roomLeft = 0.0f;  // the contact tests the wheel points: the room beside the car is within its reach
  try {
    tree.edgeContact(1);
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
}

void theFadeStopsAtTheListedSlotsAndCountsTheTick() {
  TrailTable fades{};
  std::uint32_t counter = 14;
  fades[0][0].levels[0][0] = 200;
  CHECK(stepTrailFade(counter, 1, fades));
  CHECK(counter == static_cast<std::uint32_t>(nextTrailCounter(14)));  // the counter wraps from 15 to 0
  const auto before = fades[1][1];
  CHECK(stepTrailFade(counter, 1, fades) && std::memcmp(&fades[1][1], &before, sizeof before) == 0);  // a slot beyond the listed ones is not touched
  CHECK(!stepTrailFade(counter, static_cast<std::int32_t>(kTrailSlots) + 1, fades));
}

}  // namespace

// The pad slot of a player: the pad source points it by the input mode, the autopilot at the car's own word, the player's functions read the word it names, and
// a slot that names nothing, or a recording the state does not hold, is a refusal.
void thePadSlotNamesTheWordThePlayersFunctionsRead() {
  Fixture w;
  BoundTree tree(*w.state, *w.data, w.events);
  w.state->words.livePad[0] = 0x1234;
  w.state->race.inputMode = 0;
  tree.padSource(0);
  CHECK(decodePadSlot(w.state->race.padPointers[0]).target == PadTarget::Live && decodePadSlot(w.state->race.padPointers[0]).payload == 0);
  w.state->race.inputMode = 2;  // the live word is stored in the recording buffer at the frame: an event
  w.state->race.recordingFrame = 7;
  tree.padSource(0);
  CHECK(w.events.recordedPads.size() == 1 && w.events.recordedPads[0].frame == 7 && w.events.recordedPads[0].word == 0x1234);
  w.state->race.inputMode = 5;  // the live word is cleared first
  tree.padSource(0);
  CHECK(w.state->words.livePad[0] == 0);
  w.state->race.inputMode = 7;  // playback names a word of the recording
  w.state->race.playbackFrame = 3;
  tree.padSource(0);
  CHECK(decodePadSlot(w.state->race.padPointers[0]).target == PadTarget::Recording && decodePadSlot(w.state->race.padPointers[0]).payload == 3);
  bool refused = false;
  try {
    tree.clearPad(0);
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);  // no recording buffer is held
  w.state->race.padPointers[0] = encodePadSlot({PadTarget::Car, poolCarRef(2)});
  w.state->cars[2].pulsePlanned = 0xABCD0001u;
  tree.clearPad(0);
  CHECK(w.state->cars[2].pulsePlanned == 0x00000001u);  // the car's own word is the high half of its `pulsePlanned`
  w.state->race.padPointers[0] = 0;
  refused = false;
  try {
    tree.clearPad(0);
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
  refused = false;
  try {
    tree.padSource(2);
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);  // the race has two pad slots
}

// The autopilot points the player's slot at the car's own word and gives the car the course's direction before it asks for an aim; a course of no nodes ends
// it there with a refusal, and a player with no car is refused before the slot is touched. The slot encoding round-trips.
void theAutopilotNamesTheCarsOwnWord() {
  Fixture w;
  BoundTree tree(*w.state, *w.data, w.events);
  w.data->course.nodes.clear();
  w.state->race.reverse = 0x70001u;
  w.state->race.playerList[0] = poolCarRef(1);
  bool refused = false;
  try {
    tree.autopilot(0);
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused && decodePadSlot(w.state->race.padPointers[0]).target == PadTarget::Car && decodePadSlot(w.state->race.padPointers[0]).payload == poolCarRef(1));
  CHECK(w.state->cars[1].movingAlong == 1);  // the low half of the course's direction word
  w.state->race.padPointers[1] = encodePadSlot({PadTarget::Live, 1});
  w.state->race.playerList[1] = 0;
  refused = false;
  try {
    tree.autopilot(1);
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused && decodePadSlot(w.state->race.padPointers[1]).target == PadTarget::Live);
  for (const PadSlot slot : {PadSlot{PadTarget::None, 0}, PadSlot{PadTarget::Live, 1}, PadSlot{PadTarget::Recording, kMaxRecordingFrame}, PadSlot{PadTarget::Car, 14}}) {
    const PadSlot back = decodePadSlot(encodePadSlot(slot));
    CHECK(back.target == slot.target && back.payload == slot.payload);
  }
  CHECK(encodePadSlot({}) == 0);
}

// The countdown's callees and the sound's requests act on the state and the events: a request for a sound of the second channel function (id from 0x1F4F, a clip from
// the game's memory) makes the slot play it and says so, the store of the pad driver's word is an event of its own.
void aRequestAsksTheChannelAndTheCountdownStoresItsWord() {
  Fixture w;
  w.data->sound.entries.resize(0x20);
  w.data->sound.enabled = true;
  w.data->sound.entries[0x1F4F - kSoundTableFirstId].firstWord = 0x55;
  w.data->sound.entries[0x1F4F - kSoundTableFirstId].secondWord = 0x66;
  w.state->sound.globals.currentChannel = 2;
  BoundTree tree(*w.state, *w.data, w.events);
  tree.requestSound(0x1F4F);  // the slot is not open: left
  CHECK(w.events.sound.empty());
  w.state->sound.streams.slots[2].open = 1;
  w.state->sound.streams.slots[2].buffer = 0x2000;
  tree.requestSound(0x1F4F);
  CHECK(w.events.sound.size() == 1 && std::holds_alternative<StreamMemoryClip>(w.events.sound[0]) && std::get<StreamMemoryClip>(w.events.sound[0]).place == 0x55 &&
        std::get<StreamMemoryClip>(w.events.sound[0]).blocks == 0x66 && w.state->sound.streams.slots[2].memoryClip == 1 && w.state->sound.streams.slots[2].base == 0x2000);
  bool refused = false;
  try {
    tree.requestSound(0x1F4F + 0x40);  // beyond the table of sounds
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
  tree.setRecordWord(3, 1);
  CHECK(w.events.padRecordWords.size() == 1 && w.events.padRecordWords[0].index == 3 && w.events.padRecordWords[0].value == 1);
}

int main() {
  aRequestAsksTheChannelAndTheCountdownStoresItsWord();
  theAutopilotNamesTheCarsOwnWord();
  thePadSlotNamesTheWordThePlayersFunctionsRead();
  theSearchesRefuseACourseOfNoNodes();
  theFadeStopsAtTheListedSlotsAndCountsTheTick();
  anEmptyRaceTicksThroughTheRoot();
  thePlayersAndComputersAreUpdatedInTheRootsOrder();
  aFunctionThatCannotGoOnRefusesWithAFault();
  theCourseViewsGiveEachStageItsType();
  aCarsParticlesGoIntoTheirRingSlotsAndKeepTheWordsASpawnDoesNotWrite();
  if (g_failures == 0) std::printf("bound tree: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
