#pragma once
// The scenery objects' pack (docs/behaviour/scenery-objects.md 1): R5.ALL entry `SceneryRelease::firstPackEntry + course group`, a table of entries that the game reads by number (`0x2315D0`) and the three kinds of
// entry its objects take from it that this layer lifts: a skeleton (a hierarchy entry and the rest pose that follows it), an animation (a rotation track and the translation track that follows it) and a
// rotation track of its own (the birds' wing beats). The models of entry 0 and the textures of entries 1 to 0x13 are read from the same `SceneryPack` by `assets/scenery_models.h`.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

// The table of entries over the pack's bytes (a view: the bytes outlive it). Word 0 is the count `n`, words 1 to `n` are the entries' starts: `word & ~3` from the pack's start (the low two bits are not
// part of the offset, as `0x2315D0` masks them). Many entries share a start (an empty name for the next real one), so an entry ends at the next start that is above its own, or at the pack's end.
class SceneryPack {
 public:
  SceneryPack() = default;   // an empty table (`core::Outcome` holds a default value on failure)

  // Fails for a pack too short for its table and for a start past the pack's end.
  static core::Outcome<SceneryPack> parse(std::span<const std::uint8_t> bytes);

  std::uint32_t entryCount() const { return count_; }
  // The bytes of entry `index`. Fails, saying so, for an index past the count (the game checks nothing: it would read the first bytes after the table).
  core::Outcome<std::span<const std::uint8_t>> entry(std::uint32_t index) const;

 private:
  SceneryPack(std::span<const std::uint8_t> bytes, std::uint32_t count) : bytes_(bytes), count_(count) {}
  std::uint32_t start(std::uint32_t index) const;

  std::span<const std::uint8_t> bytes_;
  std::uint32_t count_ = 0;
};

inline constexpr std::uint32_t kMaxSceneryBones = 8;   // the room a pool object has for them (`0x23ABA0` binds at most what the hierarchy says; the data's skeletons have 1 to 5)

struct ScenerySkeletonBone {
  std::int32_t parent = -1;       // an index below the bone's own, or -1
  bool translated = false;        // the translation track holds a triple for this bone
  std::array<float, 4> rest{};    // the rest pose's translation (x, y, z, w)
};

struct ScenerySkeleton {
  std::vector<ScenerySkeletonBone> bones;   // 1 to `kMaxSceneryBones`
};

// A rotation track (`0x23AC78`, `0x23AFA8`): `frames` frames of `bones` triples of unsigned 16-bit words (x, y, z; 65536 is a full turn after `(v + v) * pi * 2^-16`, `sim::stepScenery`), frame after frame.
struct SceneryRotationTrack {
  std::uint32_t bones = 0;
  std::uint32_t frames = 0;
  std::vector<std::uint16_t> words;   // frames * bones * 3
};

// The translation track: `triples` triples a frame of signed 16-bit words, the base (added to bone 0 every frame) and the scale the words are multiplied by.
struct SceneryTranslationTrack {
  std::uint32_t triples = 0;
  std::uint32_t frames = 0;
  std::array<float, 3> base{};
  float scale = 0;
  std::vector<std::int16_t> words;   // frames * triples * 3
};

struct SceneryAnimation {
  SceneryRotationTrack rotation;
  SceneryTranslationTrack translation;
};

// The skeleton whose hierarchy is entry `hierarchyEntry` and whose rest pose is the entry after it. Fails for a bone count of 0 or above `kMaxSceneryBones`, a parent that is neither -1 nor a lower index, an
// entry too short for what its count says, and a float that is not finite.
core::Outcome<ScenerySkeleton> liftScenerySkeleton(const SceneryPack& pack, std::uint32_t hierarchyEntry);

// The animation whose rotation track is entry `entry` and whose translation track is the entry after it. Fails for tracks whose frame counts differ, a frame count of 0, an entry too short for its frames, and
// a float that is not finite.
core::Outcome<SceneryAnimation> liftSceneryAnimation(const SceneryPack& pack, std::uint32_t entry);

// A rotation track of its own (the wing beats). Fails as the animation's rotation track does.
core::Outcome<SceneryRotationTrack> liftSceneryRotationTrack(const SceneryPack& pack, std::uint32_t entry);

}  // namespace kamata::assets
