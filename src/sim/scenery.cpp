#include "sim/scenery.h"

#include <string>

#include "core/race_mode.h"
#include "core/rotation.h"
#include "sim/sim_fault.h"

namespace kamata::sim {
namespace {

constexpr float kTurnUnit = 1.5258789e-05f;   // 2^-16: the literal of 0x23AFA8's angle conversion
constexpr std::size_t kRanges = 3;            // a ranged event's node ranges (words 1 to 6)
constexpr std::size_t kRotorsFirstBone = 1, kRotorsSecondBone = 2;
constexpr std::int32_t kTypeFirstRotating = 10, kTypeSecondRotating = 11;

// 0x239740: the lap code, which of an event's four node pairs starts it.
std::size_t lapCode(const SceneryInput& in) {
  if (in.raceMode == core::RaceMode::Demo) return static_cast<std::size_t>(in.lap) & 3u;   // the demo: the lap modulo 4 [code, checked by no oracle record] (the caller gives the node: the demo camera's)
  if (in.lap == in.lapThreshold) return 3;
  if (in.lap == 1) return 1;
  if (in.lap == 0) return 0;
  return 2;
}

// The node is in a range when it is not below `from` and not above `to`, both compared as the game does, as unsigned 64-bit values of the signed words (so a `from` of -1 holds no node).
bool inRange(std::int32_t node, std::int32_t from, std::int32_t to) {
  const auto wide = [](std::int32_t v) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(v)); };
  return wide(node) >= wide(from) && wide(node) <= wide(to);
}

bool inRanges(const SceneryEvent& event, std::int32_t node) {
  for (std::size_t r = 0; r < kRanges; ++r) {
    if (inRange(node, event.nodes[2 * r], event.nodes[2 * r + 1])) return true;
  }
  return false;
}

// 0x239B20 (the start function): the first slot that is not alive takes the event; none free and nothing happens, the event stays inactive and asks again next field. The object is bound to its skeleton's rest pose
// (`0x23ABA0`: every rotation zero, every translation the rest pose's) and to its animation's first frame (`0x23AC78`).
void startEvent(SceneryPool& pool, const SceneryData& data, std::size_t index, std::int32_t courseSub) {
  if (courseSub < 0 || courseSub > 2) throw SimFault("scenery 0x239740: a start on course sub " + std::to_string(courseSub) + ", and the events have light nodes for 0 to 2");
  std::size_t place = 0;
  while (place < kSceneryPool && pool.objects[place].alive) ++place;
  if (place == kSceneryPool) return;
  const SceneryEvent& event = data.events[index];
  SceneryObject& object = pool.objects[place];
  object = SceneryObject{};
  object.alive = true;
  object.type = event.type;
  object.event = static_cast<std::int32_t>(index);
  object.ranged = event.ranged;
  object.lightNode = event.lightNodes[static_cast<std::size_t>(courseSub)];
  object.animation = event.animation;
  const std::vector<ScenerySkeletonBone>& bones = data.skeletons[kSceneryTypes[static_cast<std::size_t>(event.type)].skeleton].bones;
  for (std::size_t k = 0; k < bones.size(); ++k) object.bones[k].translation = bones[k].rest;
  object.boneCount = static_cast<std::uint8_t>(bones.size());
  const SceneryLampSet& lamps = data.lamps[static_cast<std::size_t>(event.type)];
  for (std::size_t k = 0; k < lamps.count; ++k) object.blink[k] = lamps.lamps[k].blinkStart;
  pool.active[index] = true;
  pool.slot[index] = static_cast<std::uint8_t>(place);
}

// The type's sound word, and word 3 after word 2 (`0x239740` and `0x23A290` make each call twice for word 2: the types with two voices). `sounds` is null for a run with no sound.
void stopSound(ScenerySoundCalls* sounds, std::int32_t type) {
  const std::int32_t word = kSceneryTypes[static_cast<std::size_t>(type)].soundWord;
  if (sounds == nullptr || word < 0) return;
  sounds->stop(word);
  if (word == kSceneryTwoVoicesWord) sounds->stop(kScenerySecondVoiceWord);
}

void emitSound(ScenerySoundCalls* sounds, const SceneryObject& object) {
  const std::int32_t word = kSceneryTypes[static_cast<std::size_t>(object.type)].soundWord;
  if (sounds == nullptr || word < 0) return;
  const core::Vec4& place = object.bones[0].world.row[3];   // the slot's bone 0 world matrix, its last row (+4 then +0x90)
  sounds->emit(word, place);
  if (word == kSceneryTwoVoicesWord) sounds->emit(kScenerySecondVoiceWord, place);
}

// 0x239740's loop over the events, in table order.
void stepEvents(SceneryPool& pool, const SceneryData& data, const SceneryInput& in, ScenerySoundCalls* sounds) {
  const std::size_t code = lapCode(in);
  for (std::size_t i = 0; i < data.events.size(); ++i) {
    const SceneryEvent& event = data.events[i];
    if (pool.active[i]) {
      if (event.ranged && !inRanges(event, in.node)) {
        pool.active[i] = false;
        pool.objects[pool.slot[i]].alive = false;
        stopSound(sounds, pool.objects[pool.slot[i]].type);
      }
      continue;
    }
    const std::int32_t nibble = (event.courses >> ((in.courseSub & 7) << 2)) & 0xF;
    if (nibble == 0) continue;
    if (!event.ranged && (in.raceMode == core::RaceMode::FreeRun || in.raceMode == core::RaceMode::NinetyNineTrial)) continue;
    bool starts;
    if (in.raceMode == core::RaceMode::TwoPlayers) starts = event.type == kTypeFirstRotating || event.type == kTypeSecondRotating;
    else if (event.ranged) starts = inRanges(event, in.node);
    else starts = event.nodes[2 * code] == in.node;
    if (starts) startEvent(pool, data, i, in.courseSub);
  }
}

// 0x23AFA8: a triple of unsigned 16-bit words as the angles it stands for: `(v + v) * pi * 2^-16`, `2 pi` less when above pi.
core::Vec4 anglesOf(const std::uint16_t* triple, const SceneryConstants& c) {
  float lane[3];
  for (std::size_t axis = 0; axis < 3; ++axis) {
    const float f = static_cast<float>(triple[axis]);
    lane[axis] = (f + f) * c.halfTurn * kTurnUnit;
    if (c.halfTurn < lane[axis]) lane[axis] -= c.fullTurn;
  }
  return {lane[0], lane[1], lane[2], 0.0f};
}

// The bird's wing beat (types 2 and 9): the beat is picked when the second frame is 0 (`rand() % 15` of the stream), then bones 1 and on take their rotation from the beat's frame, which counts up and wraps.
void stepWings(SceneryObject& object, const SceneryData& data, SceneryMotion motion, std::size_t bones, core::LibraryRandomStream& random) {
  const std::size_t set = motion == SceneryMotion::WingsFirst ? 0 : 1;
  if (object.wingFrame == 0) object.wingPlain = !kSceneryWingAccented[set][random.value() % kSceneryWingPicks];
  const SceneryData::WingBeat& pair = data.wingBeats[set];
  const SceneryRotations& beat = object.wingPlain ? pair.plain : pair.accent;
  const std::size_t frameStart = static_cast<std::size_t>(object.wingFrame) * beat.bones;
  for (std::size_t k = 1; k < bones; ++k) object.bones[k].rotation = anglesOf(&beat.words[3 * (frameStart + k)], data.constants);
  object.wingFrame += 1;
  if (static_cast<std::int32_t>(beat.frames) <= object.wingFrame) object.wingFrame = 0;
}

// The type's own motion after the keyframes (3.4).
void stepExtraMotion(SceneryPool& pool, SceneryObject& object, const SceneryData& data, std::size_t bones) {
  const SceneryConstants& c = data.constants;
  switch (kSceneryTypes[static_cast<std::size_t>(object.type)].motion) {
    case SceneryMotion::None:
      break;
    case SceneryMotion::Rotors: {
      core::Vec4& first = object.bones[kRotorsFirstBone].rotation;
      const float y = first.y + c.rotorStep;
      first.x = 0.0f;
      first.z = 0.0f;
      first.y = c.halfTurn < y ? y - c.fullTurn : y;
      core::Vec4& second = object.bones[kRotorsSecondBone].rotation;
      const float x = second.x + c.rotorStep;
      second.x = c.halfTurn < x ? x - c.fullTurn : x;
      second.z = 0.0f;
      second.y = 0.0f;
      break;
    }
    case SceneryMotion::WingsFirst:
    case SceneryMotion::WingsSecond:
      stepWings(object, data, kSceneryTypes[static_cast<std::size_t>(object.type)].motion, bones, pool.random);
      break;
    case SceneryMotion::AngleDown: {
      pool.angle = pool.angle - c.downStep;
      object.bones[0].rotation.x = 0.0f;
      object.bones[0].rotation.z = 0.0f;
      if (pool.angle < -c.halfTurn) pool.angle = pool.angle + c.fullTurn;
      object.bones[0].rotation.y = pool.angle;
      break;
    }
    case SceneryMotion::AngleUp: {
      pool.angle = pool.angle + c.upStep;
      object.bones[0].rotation.z = 0.0f;
      object.bones[0].rotation.x = 0.0f;
      if (c.halfTurn < pool.angle) pool.angle = pool.angle - c.fullTurn;
      object.bones[0].rotation.y = pool.angle;
      break;
    }
  }
}

// 0x2313E8: the identity turned about z, then y, then x by the rotation (`0x2CA7C0`), with the translation added to the last row (`0x2CA498`).
core::Mat4 localMatrix(const SceneryBoneState& bone) {
  core::Mat4 m = core::identity();
  m = core::rotateRows(core::rotationZ(bone.rotation.z), m);
  m = core::rotateRows(core::rotationY(bone.rotation.y), m);
  m = core::rotateRows(core::rotationX(bone.rotation.x), m);
  return core::translated(m, bone.translation);
}

// `0x2CA250(out, a, b)`: every row of `b` through `a` (the row-vector product `b x a`).
core::Mat4 applied(const core::Mat4& a, const core::Mat4& b) { return {{core::transform(a, b.row[0]), core::transform(a, b.row[1]), core::transform(a, b.row[2]), core::transform(a, b.row[3])}}; }

// 0x23AFA8 for one object: the keyframes, the extra motion, the frame, the matrices. Returns true when the animation reached its end (the frame returned to 0).
bool stepObject(SceneryPool& pool, SceneryObject& object, const SceneryData& data) {
  const SceneryType& type = kSceneryTypes[static_cast<std::size_t>(object.type)];
  const std::vector<ScenerySkeletonBone>& skeleton = data.skeletons[type.skeleton].bones;
  const SceneryAnimation& animation = data.animations[static_cast<std::size_t>(object.animation)];
  const SceneryRotations& rotations = animation.rotation;
  const SceneryTranslations& translations = animation.translation;
  const std::size_t bones = skeleton.size();
  const std::size_t frame = static_cast<std::size_t>(object.frame);
  const std::uint16_t* rotationTriple = rotations.words.data() + 3 * frame * rotations.bones;
  const std::int16_t* translationTriple = translations.words.data() + 3 * frame * translations.triples;
  for (std::size_t k = 0; k < bones; ++k) {
    SceneryBoneState& bone = object.bones[k];
    if (k < rotations.bones) bone.rotation = anglesOf(rotationTriple + 3 * k, data.constants);
    if (skeleton[k].translated) {
      bone.translation = {static_cast<float>(translationTriple[0]) * translations.scale, static_cast<float>(translationTriple[1]) * translations.scale,
                          static_cast<float>(translationTriple[2]) * translations.scale, 1.0f};
      translationTriple += 3;
    }
  }
  SceneryBoneState& first = object.bones[0];
  first.translation.x = first.translation.x + translations.base[0];
  first.translation.y = first.translation.y + translations.base[1];
  first.translation.z = first.translation.z + translations.base[2];
  stepExtraMotion(pool, object, data, bones);
  object.posedFrame = object.frame;
  object.frame += 1;
  const bool ended = static_cast<std::int32_t>(rotations.frames) <= object.frame;
  if (ended) object.frame = 0;
  // A bone's world matrix is its local matrix applied after its parent's. The game then applies the object's root to each, which is the identity (rotation zero is exactly cos 1 and sin 0 in the game's sine
  // polynomial), so the matrix drawn is this one (3.3 step 5).
  for (std::size_t k = 0; k < bones; ++k) {
    const core::Mat4 local = localMatrix(object.bones[k]);
    object.bones[k].world = skeleton[k].parent < 0 ? local : applied(object.bones[static_cast<std::size_t>(skeleton[k].parent)].world, local);
  }
  return ended;
}

// 0x23A290's loop: by type, then by slot, every live object's step unless the game holds the pads, then its sound; a timed object whose animation ended is freed, its event's flag cleared and its sound stopped.
void stepObjects(SceneryPool& pool, const SceneryData& data, bool paused, ScenerySoundCalls* sounds) {
  for (std::int32_t type = 0; type < static_cast<std::int32_t>(kSceneryTypeCount); ++type) {
    for (SceneryObject& object : pool.objects) {
      if (!object.alive || object.type != type) continue;
      const bool ended = !paused && stepObject(pool, object, data);
      emitSound(sounds, object);
      if (ended && !object.ranged) {
        object.alive = false;
        pool.active[static_cast<std::size_t>(object.event)] = false;
        stopSound(sounds, object.type);
      }
    }
  }
}

// 0x23A968, the lamps of every live object (4.2): a lamp whose nibble for the course is zero is skipped (its counter does not count either); a lamp with a blink period shows while its counter is at or under
// its threshold, and the counter then counts on, back to 0 at the period, unless the game holds the pads. Bone 0's world matrix is the one the step just made.
void stepLamps(SceneryPool& pool, const SceneryData& data, const SceneryInput& in) {
  for (SceneryObject& object : pool.objects) {
    object.shownMask = 0;
    if (!object.alive) continue;
    const SceneryLampSet& set = data.lamps[static_cast<std::size_t>(object.type)];
    for (std::size_t k = 0; k < set.count; ++k) {
      const SceneryLamp& lamp = set.lamps[k];
      if (((lamp.courses >> ((in.courseSub & 7) << 2)) & 0xF) == 0) continue;
      bool shows = true;
      if (lamp.blinkPeriod != 0) {
        shows = object.blink[k] <= lamp.blinkThreshold;
        if (!in.paused) object.blink[k] = (object.blink[k] + 1) % lamp.blinkPeriod;
      }
      if (shows) object.shownMask = static_cast<std::uint8_t>(object.shownMask | (1u << k));
    }
  }
}

// 0x23B7A0 (not when the game holds the pads, 0x23A968): the beacon's angle goes on by a step and wraps; its first bone turns about y at the turning point and the second sits `arm` along z in the first's frame, which
// is the bone the lamp is drawn with. (The third bone, `arm` the other way and turned half a turn, is built by the game and never drawn.)
void stepBeacon(SceneryBeaconState& beacon, const SceneryBeacon& constants) {
  beacon.angle = beacon.angle + constants.step;
  if (constants.halfTurn < beacon.angle) beacon.angle = beacon.angle - constants.fullTurn;
  SceneryBoneState turning, arm;
  turning.rotation = {0.0f, beacon.angle, 0.0f, 1.0f};
  turning.translation = {constants.x, kSceneryBeaconY, constants.z, 1.0f};
  arm.translation = {0.0f, 0.0f, constants.arm, 1.0f};
  beacon.world = applied(localMatrix(turning), localMatrix(arm));
  beacon.turned = true;
}

void stepField(SceneryPool& pool, const SceneryData& data, const SceneryInput& in, ScenerySoundCalls* sounds) {
  if (in.reset) {
    pool.active.fill(false);
    pool.slot.fill(0);
    for (SceneryObject& object : pool.objects) object.alive = false;
  }
  if (data.events.empty()) return;
  if (data.events.size() > kSceneryPool) throw SimFault("scenery 0x239740: more events than the pool has flags");
  if (!pool.started) {
    pool.started = true;
    pool.angle = data.angleStart;
    pool.random.state = in.randomState;
  }
  stepEvents(pool, data, in, sounds);
  stepObjects(pool, data, in.paused, sounds);
  stepLamps(pool, data, in);
  if (data.beacon.present && !in.paused) stepBeacon(pool.beacon, data.beacon);
}

}  // namespace

void stepScenery(SceneryPool& pool, const SceneryData& data, const SceneryInput& input, ScenerySoundCalls& sounds) { stepField(pool, data, input, &sounds); }

void stepScenery(SceneryPool& pool, const SceneryData& data, const SceneryInput& input) { stepField(pool, data, input, nullptr); }

void lightScenery(SceneryPool& pool, const LightData& light) {
  if (light.nodeCount == 0) return;
  for (SceneryObject& object : pool.objects) {
    if (!object.alive) continue;
    if (object.lightNode < 0 || static_cast<std::uint32_t>(object.lightNode) >= light.nodeCount) throw SimFault("scenery 0x22AF78: an object's light node " + std::to_string(object.lightNode) + " is outside the course's light");
    object.light = sceneryLight(light, static_cast<std::uint32_t>(object.lightNode));
    object.lit = true;
  }
}

}  // namespace kamata::sim
