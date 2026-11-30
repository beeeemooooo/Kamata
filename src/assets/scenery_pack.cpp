#include "assets/scenery_pack.h"

#include <bit>
#include <cmath>
#include <string>

#include "core/byte_io.h"

namespace kamata::assets {
namespace {

using Bytes = std::span<const std::uint8_t>;

constexpr std::uint32_t kRotationHeader = 8, kTranslationHeader = 0x20;   // the tracks' headers: four 16-bit words; and at 0x10 the base, at 0x1C the scale
constexpr std::uint32_t kRestHeader = 0x10, kRestStride = 0x10;           // the rest pose: a record of four floats for each bone from byte 0x10

float floatAt(Bytes entry, std::size_t at) {
  core::ByteReader reader(entry.subspan(at));
  return std::bit_cast<float>(reader.u32());
}

std::string named(const char* what, std::uint32_t entry) { return std::string("scenery pack: ") + what + " (entry " + std::to_string(entry) + ")"; }

// The rotation track at the start of `entry` (`0x23AC78`, `0x23AFA8`). The header's two unread words are not read.
core::Outcome<SceneryRotationTrack> readRotationTrack(Bytes entry, std::uint32_t number) {
  using Result = core::Outcome<SceneryRotationTrack>;
  core::ByteReader reader(entry);
  SceneryRotationTrack track;
  track.bones = reader.u16();
  track.frames = reader.u16();
  if (!reader.ok()) return Result::failure(named("a rotation track shorter than its header", number));
  if (track.frames == 0) return Result::failure(named("a rotation track of no frames", number));
  const std::uint64_t words = std::uint64_t{track.frames} * track.bones * 3;
  if (kRotationHeader + 2 * words > entry.size()) return Result::failure(named("a rotation track too short for its frames", number));
  core::ByteReader data(entry.subspan(kRotationHeader));
  track.words.resize(static_cast<std::size_t>(words));
  for (std::uint16_t& word : track.words) word = data.u16();
  return Result::success(std::move(track));
}

core::Outcome<SceneryTranslationTrack> readTranslationTrack(Bytes entry, std::uint32_t number) {
  using Result = core::Outcome<SceneryTranslationTrack>;
  core::ByteReader reader(entry);
  SceneryTranslationTrack track;
  track.triples = reader.u16();
  track.frames = reader.u16();
  if (!reader.ok() || entry.size() < kTranslationHeader) return Result::failure(named("a translation track shorter than its header", number));
  if (track.frames == 0) return Result::failure(named("a translation track of no frames", number));
  const std::uint64_t words = std::uint64_t{track.frames} * track.triples * 3;
  if (kTranslationHeader + 2 * words > entry.size()) return Result::failure(named("a translation track too short for its frames", number));
  for (std::size_t axis = 0; axis < 3; ++axis) track.base[axis] = floatAt(entry, 0x10 + 4 * axis);
  track.scale = floatAt(entry, 0x1C);
  if (!std::isfinite(track.base[0]) || !std::isfinite(track.base[1]) || !std::isfinite(track.base[2]) || !std::isfinite(track.scale)) return Result::failure(named("a translation track with a float that is not finite", number));
  core::ByteReader data(entry.subspan(kTranslationHeader));
  track.words.resize(static_cast<std::size_t>(words));
  for (std::int16_t& word : track.words) word = static_cast<std::int16_t>(data.u16());
  return Result::success(std::move(track));
}

}  // namespace

core::Outcome<SceneryPack> SceneryPack::parse(Bytes bytes) {
  using Result = core::Outcome<SceneryPack>;
  core::ByteReader reader(bytes);
  const std::uint32_t count = reader.u32();
  if (!reader.ok() || std::uint64_t{4} + std::uint64_t{4} * count > bytes.size()) return Result::failure("scenery pack: a pack shorter than its table");
  SceneryPack pack(bytes, count);
  for (std::uint32_t i = 0; i < count; ++i) {
    if (pack.start(i) > bytes.size()) return Result::failure("scenery pack: entry " + std::to_string(i) + " starts past the pack");
  }
  return Result::success(pack);
}

std::uint32_t SceneryPack::start(std::uint32_t index) const {
  core::ByteReader reader(bytes_.subspan(4 + 4 * std::size_t{index}));
  return reader.u32() & ~3u;
}

core::Outcome<Bytes> SceneryPack::entry(std::uint32_t index) const {
  using Result = core::Outcome<Bytes>;
  if (index >= count_) return Result::failure("scenery pack: entry " + std::to_string(index) + ", and the pack holds " + std::to_string(count_));
  const std::uint32_t from = start(index);
  std::uint32_t to = static_cast<std::uint32_t>(bytes_.size());
  for (std::uint32_t i = 0; i < count_; ++i) {
    const std::uint32_t other = start(i);
    if (other > from && other < to) to = other;
  }
  return Result::success(bytes_.subspan(from, to - from));
}

core::Outcome<ScenerySkeleton> liftScenerySkeleton(const SceneryPack& pack, std::uint32_t hierarchyEntry) {
  using Result = core::Outcome<ScenerySkeleton>;
  const auto hierarchy = pack.entry(hierarchyEntry);
  const auto rest = pack.entry(hierarchyEntry + 1);
  if (!hierarchy.ok()) return Result::failure(hierarchy.error);
  if (!rest.ok()) return Result::failure(rest.error);
  core::ByteReader words(hierarchy.value);
  const std::uint32_t count = words.u16();
  if (!words.ok() || count == 0 || count > kMaxSceneryBones) return Result::failure(named("a skeleton of no bones, or of more than the pool holds", hierarchyEntry));
  if (8 + 4 * std::size_t{count} > hierarchy.value.size()) return Result::failure(named("a hierarchy too short for its bones", hierarchyEntry));
  if (kRestHeader + kRestStride * std::size_t{count} > rest.value.size()) return Result::failure(named("a rest pose too short for its bones", hierarchyEntry + 1));
  ScenerySkeleton skeleton;
  skeleton.bones.resize(count);
  core::ByteReader parents(hierarchy.value.subspan(8));            // words 4 to 4 + n: the parents
  core::ByteReader flags(hierarchy.value.subspan(8 + 2 * std::size_t{count}));   // words 4 + n to 4 + 2n: the flags
  for (std::uint32_t k = 0; k < count; ++k) {
    ScenerySkeletonBone& bone = skeleton.bones[k];
    bone.parent = static_cast<std::int16_t>(parents.u16());
    bone.translated = flags.u16() != 0;
    if (bone.parent < -1 || (bone.parent >= 0 && static_cast<std::uint32_t>(bone.parent) >= k)) return Result::failure(named("a bone whose parent is neither -1 nor a lower index", hierarchyEntry));
    for (std::size_t lane = 0; lane < 4; ++lane) {
      bone.rest[lane] = floatAt(rest.value, kRestHeader + kRestStride * k + 4 * lane);
      if (!std::isfinite(bone.rest[lane])) return Result::failure(named("a rest pose with a float that is not finite", hierarchyEntry + 1));
    }
  }
  return Result::success(std::move(skeleton));
}

core::Outcome<SceneryAnimation> liftSceneryAnimation(const SceneryPack& pack, std::uint32_t entry) {
  using Result = core::Outcome<SceneryAnimation>;
  const auto rotationBytes = pack.entry(entry);
  const auto translationBytes = pack.entry(entry + 1);
  if (!rotationBytes.ok()) return Result::failure(rotationBytes.error);
  if (!translationBytes.ok()) return Result::failure(translationBytes.error);
  auto rotation = readRotationTrack(rotationBytes.value, entry);
  if (!rotation.ok()) return Result::failure(rotation.error);
  auto translation = readTranslationTrack(translationBytes.value, entry + 1);
  if (!translation.ok()) return Result::failure(translation.error);
  if (rotation.value.frames != translation.value.frames) return Result::failure(named("an animation whose two tracks have different frame counts", entry));
  return Result::success(SceneryAnimation{std::move(rotation.value), std::move(translation.value)});
}

core::Outcome<SceneryRotationTrack> liftSceneryRotationTrack(const SceneryPack& pack, std::uint32_t entry) {
  const auto bytes = pack.entry(entry);
  if (!bytes.ok()) return core::Outcome<SceneryRotationTrack>::failure(bytes.error);
  return readRotationTrack(bytes.value, entry);
}

}  // namespace kamata::assets
