#include "load/scenery_data_load.h"

#include <bit>
#include <set>
#include <string>
#include <utility>

#include "assets/scenery_events.h"
#include "assets/scenery_pack.h"
#include "sim/scenery.h"
#include "sim/scenery_types.h"

static_assert(kamata::assets::kMaxSceneryBones == kamata::sim::kMaxSceneryBoneSlots && kamata::assets::kSceneryTypes == static_cast<std::int16_t>(kamata::sim::kSceneryTypeCount) && kamata::assets::kMaxSceneryEvents == kamata::sim::kSceneryPool,
              "the lifted records and the step's pool have the same room");

namespace kamata::load {
namespace {

using Result = core::Outcome<sim::SceneryData>;

Result fail(const std::string& what) { return Result::failure("scenery data: " + what); }

sim::SceneryRotations rotationsOf(assets::SceneryRotationTrack track) { return {track.bones, track.frames, std::move(track.words)}; }

sim::SceneryAnimation animationOf(assets::SceneryAnimation animation) {
  sim::SceneryTranslations translations{animation.translation.triples, animation.translation.frames, animation.translation.base, animation.translation.scale, std::move(animation.translation.words)};
  return {rotationsOf(std::move(animation.rotation)), std::move(translations)};
}

sim::ScenerySkeleton skeletonOf(const assets::ScenerySkeleton& skeleton) {
  sim::ScenerySkeleton out;
  for (const assets::ScenerySkeletonBone& bone : skeleton.bones) out.bones.push_back({bone.parent, bone.translated, {bone.rest[0], bone.rest[1], bone.rest[2], bone.rest[3]}});
  return out;
}

std::size_t translatedBones(const sim::ScenerySkeleton& skeleton) {
  std::size_t count = 0;
  for (const sim::ScenerySkeletonBone& bone : skeleton.bones) count += bone.translated ? 1 : 0;
  return count;
}

// The words of the executable's data section: each copy of pi and of 2 pi the game's code reads must be the same value, since the step keeps one of each.
core::Outcome<sim::SceneryConstants> readConstants(const assets::ReleaseInfo& release, const assets::ExecutableImage& image) {
  using Constants = core::Outcome<sim::SceneryConstants>;
  const assets::SceneryRelease& words = release.scenery;
  assets::ImageReader reader(image);
  const auto word = [&](std::uint32_t below) { return reader.f32(release.loader.globalPointer - below); };
  sim::SceneryConstants c;
  c.halfTurn = word(words.halfTurn[0]);
  c.fullTurn = word(words.fullTurn[0]);
  c.rotorStep = word(words.rotorStep);
  c.downStep = word(words.downStep);
  c.upStep = word(words.upStep);
  bool copies = std::bit_cast<std::uint32_t>(word(words.negativeHalfTurn)) == std::bit_cast<std::uint32_t>(-c.halfTurn);
  for (const std::uint32_t below : words.halfTurn) copies = copies && std::bit_cast<std::uint32_t>(word(below)) == std::bit_cast<std::uint32_t>(c.halfTurn);
  for (const std::uint32_t below : words.fullTurn) copies = copies && std::bit_cast<std::uint32_t>(word(below)) == std::bit_cast<std::uint32_t>(c.fullTurn);
  if (!reader.status().ok()) return Constants::failure(reader.status().error);
  if (!copies) return Constants::failure("the copies of pi and 2 pi the motion reads are not all the same value");
  return Constants::success(c);
}

// The skeleton a type binds, lifted the first time an event names it (only the skeletons the events' types name are read: a group's pack may hold other data in the entries of a skeleton no event of the group uses,
// group 6's last), and checked against the type: part `i` of an object is drawn with the world matrix of bone `i`, and a skeleton of one bone draws every part with bone 0 (docs/behaviour/scenery-objects.md 2.1), so any
// other skeleton needs a bone for each part, and the type with rotors needs the body and two rotors.
core::Status loadSkeleton(const assets::SceneryPack& pack, const sim::SceneryType& type, sim::ScenerySkeleton& skeleton, const std::string& at) {
  if (skeleton.bones.empty()) {
    const auto lifted = assets::liftScenerySkeleton(pack, sim::kScenerySkeletonFirstEntry + 2 * type.skeleton);
    if (!lifted.ok()) return core::failed("scenery data: " + lifted.error);
    skeleton = skeletonOf(lifted.value);
  }
  if (skeleton.bones.size() != 1 && skeleton.bones.size() < type.parts) return core::failed("scenery data: " + at + " has a type of " + std::to_string(type.parts) + " parts and a skeleton of " + std::to_string(skeleton.bones.size()) + " bones");
  if (type.motion == sim::SceneryMotion::Rotors && skeleton.bones.size() < sim::kSceneryRotorBones) return core::failed("scenery data: " + at + " has a type whose rotors need " + std::to_string(sim::kSceneryRotorBones) + " bones");
  return core::done();
}

// An event that exists on the course names the node whose light lights its object there, which the course's light must have (2.2).
core::Status checkLightNode(const assets::SceneryEventRecord& record, const SceneryRequest& request, const std::string& at) {
  if (request.courseSub >= 3 || ((record.courses >> (4 * request.courseSub)) & 0xF) == 0) return core::done();
  const std::int32_t light = record.lightNodes[request.courseSub];
  if (light >= 0 && static_cast<std::uint32_t>(light) < request.lightNodes) return core::done();
  return core::failed("scenery data: " + at + " names light node " + std::to_string(light) + " on course " + std::to_string(request.courseSub) + ", and the light covers " + std::to_string(request.lightNodes));
}

// The place in `animations` of the animation of pack entry `entry`, lifted the first time an event names it (events that share an entry share the animation).
core::Outcome<std::size_t> animationIndex(const assets::SceneryPack& pack, std::int32_t entry, std::vector<std::int32_t>& entries, std::vector<sim::SceneryAnimation>& animations, const std::string& at) {
  using Index = core::Outcome<std::size_t>;
  for (std::size_t place = 0; place < entries.size(); ++place) {
    if (entries[place] == entry) return Index::success(place);
  }
  if (entry < 0) return Index::failure("scenery data: " + at + " names animation entry " + std::to_string(entry));
  const auto lifted = assets::liftSceneryAnimation(pack, static_cast<std::uint32_t>(entry));
  if (!lifted.ok()) return Index::failure("scenery data: " + lifted.error);
  entries.push_back(entry);
  animations.push_back(animationOf(lifted.value));
  return Index::success(animations.size() - 1);
}

sim::SceneryEvent eventOf(const assets::SceneryEventRecord& record, std::size_t animation) {
  sim::SceneryEvent event;
  event.courses = record.courses;
  for (std::size_t n = 0; n < event.nodes.size(); ++n) event.nodes[n] = record.nodes[n];
  event.type = record.type;
  event.animation = static_cast<std::int32_t>(animation);
  for (std::size_t n = 0; n < event.lightNodes.size(); ++n) event.lightNodes[n] = record.lightNodes[n];
  event.ranged = record.ranged;
  return event;
}

// The two sets of wing-beat tracks, for the sets a bird of the table takes (`beatSkeleton[set]` is the skeleton of the bird that takes it, -1 for none).
core::Status loadWingBeats(const assets::SceneryPack& pack, const std::array<std::int32_t, 2>& beatSkeleton, sim::SceneryData& data) {
  for (std::size_t set = 0; set < beatSkeleton.size(); ++set) {
    if (beatSkeleton[set] < 0) continue;
    const auto accent = assets::liftSceneryRotationTrack(pack, sim::kSceneryWingEntries[set].accent);
    const auto plain = assets::liftSceneryRotationTrack(pack, sim::kSceneryWingEntries[set].plain);
    if (!accent.ok()) return core::failed("scenery data: " + accent.error);
    if (!plain.ok()) return core::failed("scenery data: " + plain.error);
    const std::size_t birdBones = data.skeletons[static_cast<std::size_t>(beatSkeleton[set])].bones.size();
    if (accent.value.bones < birdBones || plain.value.bones < birdBones) return core::failed("scenery data: a wing-beat track holds fewer bones than the bird's skeleton");
    data.wingBeats[set] = {rotationsOf(accent.value), rotationsOf(plain.value)};
  }
  return core::done();
}

// The words of the executable's data section the lamps and the beacon read (4.1, 4.4): the lamps' floats, the beacon's floats and its colour record, four words each below 256.
core::Status readLampsAndBeacon(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, const SceneryRequest& request, sim::SceneryData& data) {
  const assets::SceneryRelease& words = release.scenery;
  assets::ImageReader reader(image);
  sim::SceneryLampWords lampWords;
  for (std::size_t i = 0; i < lampWords.size(); ++i) lampWords[i] = reader.f32(words.lampWords + 4 * static_cast<std::uint32_t>(i));
  data.lamps = sim::makeSceneryLampTable(lampWords);
  data.beacon = {sim::sceneryBeaconOn(static_cast<std::int32_t>(request.group), static_cast<std::int32_t>(request.courseSub)),
                 reader.f32(words.beaconStep), reader.f32(words.beaconHalfTurn), reader.f32(words.beaconFullTurn),
                 reader.f32(words.beaconX), reader.f32(words.beaconZ), reader.f32(words.beaconArm), reader.f32(words.beaconFacing),
                 {}};
  for (std::uint32_t channel = 0; channel < data.beacon.colour.size(); ++channel) {
    const std::uint32_t word = reader.u32(words.beaconColour + 4 * channel);
    if (word > 0xFF) return core::failed("scenery data: the beacon's colour record holds " + std::to_string(word) + ", which is no colour channel");
    data.beacon.colour[channel] = static_cast<std::uint8_t>(word);
  }
  if (!reader.status().ok()) return core::failed("scenery data: " + reader.status().error);
  return core::done();
}

// The twelve floats of the positional sound (scenery-objects.md 7.2), in the order the code reads them from gp - 0x6CDC: for each word the volume's factor, then (except words 1 and 4, whose pitch
// factor is the code's 1.0) the pitch's, then the helicopter's second voice's two volume factors. A release whose offset leaves no room for twelve words below the global pointer is refused.
constexpr std::uint32_t kSoundFactorWords = 12;
core::Status readSoundFactors(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, sim::ScenerySoundFactors& sound) {
  if (release.scenery.soundWords < 4 * (kSoundFactorWords - 1)) return core::failed("scenery data: the release names no room for the positional sound's twelve factors below the global pointer");
  assets::ImageReader reader(image);
  std::uint32_t below = release.scenery.soundWords;
  const auto next = [&] {
    const float value = reader.f32(release.loader.globalPointer - below);
    below -= 4;
    return value;
  };
  constexpr float kCodeRatio = 1.0f;   // `lui 0x3F80` in the cases of words 1 and 4
  for (std::size_t word = 0; word < sound.volumeScale.size(); ++word) {
    sound.volumeScale[word] = next();
    sound.pitchRatio[word] = word == 1 || word == 4 ? kCodeRatio : next();
  }
  sound.secondStartScale = next();
  sound.secondFollowScale = next();
  if (!reader.status().ok()) return core::failed("scenery data: " + reader.status().error);
  return core::done();
}

}  // namespace

core::Outcome<sim::SceneryData> loadSceneryData(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, std::span<const std::uint8_t> pack, const SceneryRequest& request) {
  const auto records = assets::readSceneryEvents(image, release, request.group, request.reverse, request.replayTable);
  if (!records.ok()) return fail(records.error);
  sim::SceneryData data;
  if (records.value.empty()) return Result::success(std::move(data));

  const auto lifted = assets::SceneryPack::parse(pack);
  if (!lifted.ok()) return fail(lifted.error);
  std::array<std::int32_t, 2> beatSkeleton = {-1, -1};   // the skeleton of the birds that take each set of wing beats, -1 when no event does
  std::vector<std::int32_t> animationEntries;            // the pack entry of each of `data.animations`
  for (std::size_t i = 0; i < records.value.size(); ++i) {
    const assets::SceneryEventRecord& record = records.value[i];
    const std::string at = "event " + std::to_string(i) + " of group " + std::to_string(request.group);
    const sim::SceneryType& type = sim::kSceneryTypes[static_cast<std::size_t>(record.type)];
    if (!type.exists()) return fail(at + " has type " + std::to_string(record.type) + ", which the game's start function has no case for");
    sim::ScenerySkeleton& skeleton = data.skeletons[type.skeleton];
    if (const auto s = loadSkeleton(lifted.value, type, skeleton, at); !s.ok()) return Result::failure(s.error);
    if (type.motion == sim::SceneryMotion::WingsFirst) beatSkeleton[0] = type.skeleton;
    if (type.motion == sim::SceneryMotion::WingsSecond) beatSkeleton[1] = type.skeleton;
    if (const auto s = checkLightNode(record, request, at); !s.ok()) return Result::failure(s.error);
    const auto animation = animationIndex(lifted.value, record.animation, animationEntries, data.animations, at);
    if (!animation.ok()) return Result::failure(animation.error);
    if (translatedBones(skeleton) > data.animations[animation.value].translation.triples) return fail(at + " has a skeleton with more translated bones than its animation's frames hold triples");
    data.events.push_back(eventOf(record, animation.value));
  }
  if (const auto s = loadWingBeats(lifted.value, beatSkeleton, data); !s.ok()) return Result::failure(s.error);

  auto constants = readConstants(release, image);
  if (!constants.ok()) return fail(constants.error);
  data.constants = constants.value;
  assets::ImageReader reader(image);
  data.angleStart = reader.f32(release.scenery.sharedAngle);
  if (!reader.status().ok()) return fail(reader.status().error);
  if (const auto s = readLampsAndBeacon(release, image, request, data); !s.ok()) return Result::failure(s.error);
  if (const auto s = readSoundFactors(release, image, data.sound); !s.ok()) return Result::failure(s.error);
  return Result::success(std::move(data));
}

core::Outcome<std::vector<assets::SceneryTypeRequest>> sceneryTypeRequests(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, std::uint32_t group, bool reverse, bool replayTable) {
  using Requests = core::Outcome<std::vector<assets::SceneryTypeRequest>>;
  const auto records = assets::readSceneryEvents(image, release, group, reverse, replayTable);
  if (!records.ok()) return Requests::failure("scenery types: " + records.error);
  std::set<std::int16_t> named;
  for (const assets::SceneryEventRecord& record : records.value) named.insert(record.type);
  std::vector<assets::SceneryTypeRequest> requests;
  for (const std::int16_t number : named) {
    const sim::SceneryType& type = sim::kSceneryTypes[static_cast<std::size_t>(number)];
    if (!type.exists()) return Requests::failure("scenery types: an event of group " + std::to_string(group) + " has type " + std::to_string(number) + ", which the game's start function has no case for");
    requests.push_back({static_cast<std::uint32_t>(number), type.firstPart, type.parts, type.texture, type.environment});
  }
  return Requests::success(std::move(requests));
}

}  // namespace kamata::load
