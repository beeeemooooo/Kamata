#include "assets/cinematic_character.h"

#include <bit>
#include <cmath>
#include <string>

#include "assets/cinematic_cameras.h"
#include "assets/r5_pack.h"
#include "core/byte_io.h"
#include "core/status.h"

namespace kamata::assets {
namespace {

constexpr std::uint16_t kPartMagic = 0x5946;       // "FY"
constexpr std::size_t kHeaderBytes = 0x10;
constexpr std::size_t kPartBytes = 0x30;
constexpr std::size_t kGroupBytes = 32;
constexpr std::uint16_t kNoBone = 0xFFFF;
constexpr float kNormalScale = 4096.0f;
constexpr float kNormalTolerance = 5e-3f;
constexpr std::size_t kTrackHeaderBytes = 16;
constexpr std::size_t kRotationHeaderBytes = 8;   // 0x230658 reads the angles at +8 (the survey's 16 skipped the first frame's first bone)
constexpr std::size_t kAlign = 16;

std::size_t aligned(std::size_t bytes) { return (bytes + kAlign - 1) / kAlign * kAlign; }

std::string where(std::size_t part) { return "part " + std::to_string(part) + ": "; }

bool inside(std::size_t offset, std::size_t bytes, std::size_t size) { return offset <= size && bytes <= size - offset; }

}  // namespace

core::Outcome<std::vector<CharacterPart>> readCharacterParts(std::span<const std::uint8_t> section, std::uint32_t bones) {
  using Result = core::Outcome<std::vector<CharacterPart>>;
  core::ByteReader head(section);
  if (head.u16() != kPartMagic) return Result::failure("the section is not a part set (no \"FY\")");
  const std::uint32_t count = head.u16();
  if (!head.ok() || count == 0) return Result::failure("the part set has no parts");
  const std::size_t tableEnd = kHeaderBytes + count * kPartBytes;
  if (tableEnd > section.size()) return Result::failure("the part records pass the end of the section");
  std::vector<CharacterPart> parts(count);
  std::size_t nextGroups = tableEnd;   // the skin groups follow the part records, in part order
  for (std::uint32_t i = 0; i < count; ++i) {
    core::ByteReader r(section.subspan(kHeaderBytes + i * kPartBytes, kPartBytes));
    std::array<std::uint16_t, 8> h{};
    for (auto& v : h) v = r.u16();
    const std::uint32_t pool0 = r.u32(), pool1 = r.u32(), positionsAt = r.u32(), normalsAt = r.u32();
    const std::uint16_t groupsAt = r.u16();
    r.raw(6);
    const std::uint64_t tex0 = r.u64();
    CharacterPart& part = parts[i];
    part.stripOffset = pool0;
    part.texcoordOffset = pool1;
    part.tex0 = tex0;
    part.skinned = h[0] != 0;
    part.counts = {h[1], h[2], h[3], h[4]};
    const std::uint32_t groups = h[5], vertices = h[6];
    if (h[6] != h[7]) return Result::failure(where(i) + "the two vertex counts differ");
    if (pool0 >= section.size() || pool1 >= section.size()) return Result::failure(where(i) + "a pool starts outside the section");
    if (!part.skinned) {
      if (groups != 0) return Result::failure(where(i) + "a rigid part with skin groups");
      if (!inside(positionsAt, std::size_t{vertices} * 6, section.size()) || !inside(normalsAt, std::size_t{vertices} * 6, section.size())) return Result::failure(where(i) + "the vertices pass the end of the section");
      for (std::uint32_t v = 0; v < vertices; ++v) {
        core::ByteReader p(section.subspan(positionsAt + std::size_t{v} * 6, 6)), n(section.subspan(normalsAt + std::size_t{v} * 6, 6));
        part.positions.push_back({static_cast<std::int16_t>(p.u16()), static_cast<std::int16_t>(p.u16()), static_cast<std::int16_t>(p.u16())});
        part.normals.push_back({static_cast<std::int16_t>(n.u16()) / kNormalScale, static_cast<std::int16_t>(n.u16()) / kNormalScale, static_cast<std::int16_t>(n.u16()) / kNormalScale});
      }
    } else {
      if (groupsAt != nextGroups) return Result::failure(where(i) + "its skin groups do not follow the last part's");
      if (!inside(groupsAt, std::size_t{groups} * kGroupBytes, section.size())) return Result::failure(where(i) + "the skin groups pass the end of the section");
      nextGroups += std::size_t{groups} * kGroupBytes;
      std::uint32_t sum = 0;
      for (std::uint32_t g = 0; g < groups; ++g) {
        core::ByteReader r2(section.subspan(groupsAt + std::size_t{g} * kGroupBytes, kGroupBytes));
        CharacterSkinGroup group;
        for (auto& b : group.bones) {
          b = r2.u16();
          if (b != kNoBone && b >= bones) return Result::failure(where(i) + "a skin group names bone " + std::to_string(b) + " of " + std::to_string(bones));
        }
        group.vertexCount = r2.u16();
        if (r2.u16() != group.vertexCount) return Result::failure(where(i) + "a skin group's two vertex counts differ");
        r2.u16();
        r2.u16();
        const std::uint32_t offset = r2.u32();
        group.weightsOffset = r2.u32();
        const std::uint32_t normalOffset = r2.u32();
        group.blockOffset = offset;
        if (normalOffset != offset) return Result::failure(where(i) + "a skin group's position and normal offsets differ");
        const std::size_t bytes = std::size_t{group.vertexCount} * 6;
        if (!inside(positionsAt + offset, bytes, section.size()) || !inside(normalsAt + offset, bytes, section.size())) return Result::failure(where(i) + "a skin group's vertices pass the end of the section");
        for (std::uint32_t v = 0; v < group.vertexCount; ++v) {
          core::ByteReader p(section.subspan(positionsAt + offset + std::size_t{v} * 6, 6)), n(section.subspan(normalsAt + offset + std::size_t{v} * 6, 6));
          part.positions.push_back({static_cast<std::int16_t>(p.u16()), static_cast<std::int16_t>(p.u16()), static_cast<std::int16_t>(p.u16())});
          part.normals.push_back({static_cast<std::int16_t>(n.u16()) / kNormalScale, static_cast<std::int16_t>(n.u16()) / kNormalScale, static_cast<std::int16_t>(n.u16()) / kNormalScale});
        }
        sum += group.vertexCount;
        part.groups.push_back(group);
      }
      if (sum != vertices) return Result::failure(where(i) + "its skin groups hold " + std::to_string(sum) + " vertices, not " + std::to_string(vertices));
    }
    for (const auto& n : part.normals) {
      const float length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
      if (!(std::fabs(length - 1.0f) <= kNormalTolerance)) return Result::failure(where(i) + "a normal is not a unit vector");
    }
  }
  return Result::success(std::move(parts));
}

CharacterTexture decodeTexture(std::uint64_t tex0) {
  CharacterTexture t;
  t.pictureBlock = static_cast<std::uint32_t>(tex0 & 0x3FFF);
  t.bufferWidth = static_cast<std::uint32_t>((tex0 >> 14) & 0x3F);
  t.format = static_cast<std::uint32_t>((tex0 >> 20) & 0x3F);
  t.widthLog2 = static_cast<std::uint32_t>((tex0 >> 26) & 0xF);
  t.heightLog2 = static_cast<std::uint32_t>((tex0 >> 30) & 0xF);
  t.hasAlpha = ((tex0 >> 34) & 1) != 0;
  t.paletteBlock = static_cast<std::uint32_t>((tex0 >> 37) & 0x3FFF);
  t.paletteFormat = static_cast<std::uint32_t>((tex0 >> 51) & 0xF);
  return t;
}

core::Outcome<CharacterPartSetHeader> readCharacterPartSetHeader(std::span<const std::uint8_t> section) {
  using Result = core::Outcome<CharacterPartSetHeader>;
  core::ByteReader r(section);
  if (r.u16() != kPartMagic) return Result::failure("the section is not a part set (no \"FY\")");
  r.raw(6);
  CharacterPartSetHeader h;
  h.positionScale = std::bit_cast<float>(r.u32());
  h.morphScale = std::bit_cast<float>(r.u32());
  if (!r.ok() || !std::isfinite(h.positionScale) || !(h.positionScale > 0.0f)) return Result::failure("the part set's scale is not a positive float");
  return Result::success(h);
}

core::Status readCharacterGeometry(std::span<const std::uint8_t> section, std::vector<CharacterPart>& parts) {
  constexpr std::size_t kRecordBytes = 8;
  constexpr std::size_t kWeightBytes = 4;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    CharacterPart& part = parts[i];
    const std::uint32_t vertices = static_cast<std::uint32_t>(part.positions.size());
    const std::uint32_t stripCount = part.counts[1], batches = part.counts[2], texcoords = part.counts[3];
    if (!inside(part.texcoordOffset, std::size_t{texcoords} * 8, section.size())) return core::failed(where(i) + "the texture coordinates pass the end of the section");
    part.texcoords.assign(texcoords, {});
    for (std::uint32_t t = 0; t < texcoords; ++t) {
      core::ByteReader r(section.subspan(part.texcoordOffset + std::size_t{t} * 8, 8));
      part.texcoords[t] = {r.u32(), r.u32()};
    }
    std::size_t at = part.stripOffset;
    std::uint32_t ends = 0;
    part.strips.clear();
    for (std::uint32_t s = 0; s < stripCount; ++s) {
      if (!inside(at, kRecordBytes, section.size())) return core::failed(where(i) + "a strip starts outside the section");
      core::ByteReader head(section.subspan(at, 2));
      const std::int16_t n = static_cast<std::int16_t>(head.u16());
      if (n < 1 || !inside(at, std::size_t{static_cast<std::uint16_t>(n)} * kRecordBytes, section.size())) return core::failed(where(i) + "a strip of " + std::to_string(n) + " vertices passes the end of the section");
      CharacterStrip strip;
      strip.records.resize(static_cast<std::size_t>(n));
      for (auto& rec : strip.records) {
        core::ByteReader r(section.subspan(at, kRecordBytes));
        rec.flags = r.u16();
        rec.position = r.u16();
        rec.normal = r.u16();
        rec.texcoord = r.u16();
        at += kRecordBytes;
        if (rec.position >= vertices || rec.normal >= vertices || rec.texcoord >= texcoords) return core::failed(where(i) + "a strip record names a vertex or a texture coordinate that the part does not have");
      }
      strip.endsBatch = (strip.records.back().flags & 0x8000u) != 0;
      if (strip.endsBatch) ++ends;
      part.strips.push_back(std::move(strip));
    }
    if (stripCount != 0 && !part.strips.back().endsBatch) return core::failed(where(i) + "the last strip does not end its batch");
    if (ends != batches) return core::failed(where(i) + std::to_string(ends) + " batches, not " + std::to_string(batches));
    part.weights.clear();
    if (part.skinned) {
      for (const CharacterSkinGroup& g : part.groups) {
        if (!inside(g.weightsOffset, std::size_t{g.vertexCount} * kWeightBytes, section.size())) return core::failed(where(i) + "a skin group's weights pass the end of the section");
        for (std::uint32_t v = 0; v < g.vertexCount; ++v) {
          std::array<std::uint8_t, 4> w{};
          std::uint32_t sum = 0;
          for (std::size_t k = 0; k < 4; ++k) {
            w[k] = section[g.weightsOffset + std::size_t{v} * kWeightBytes + k];
            sum += w[k];
          }
          if (sum < 252 || sum > 255) return core::failed(where(i) + "a vertex's weights sum to " + std::to_string(sum));
          part.weights.push_back(w);
        }
      }
    }
  }
  return core::done();
}

core::Outcome<VertexAnimationSet> readVertexAnimationSet(std::span<const std::uint8_t> section, std::span<const std::uint32_t> vertexCountOf) {
  using Result = core::Outcome<VertexAnimationSet>;
  constexpr std::uint16_t kSetMagic = 0x5A46;   // "FZ"
  constexpr std::size_t kEntryBytes = 0x20;
  core::ByteReader head(section);
  if (head.u16() != kSetMagic) return Result::failure("the section is not a vertex-animation set (no \"FZ\")");
  const std::uint32_t count = head.u16();
  head.raw(4);
  VertexAnimationSet set;
  set.scale = std::bit_cast<float>(head.u32());
  set.firstCounter = head.u16();
  set.lastCounter = head.u16();
  if (!head.ok() || !std::isfinite(set.scale) || !(set.scale > 0.0f)) return Result::failure("the set's scale is not a positive float");
  if (!inside(kHeaderBytes, std::size_t{count} * kEntryBytes, section.size())) return Result::failure("the set's entries pass the end of the section");
  for (std::uint32_t i = 0; i < count; ++i) {
    core::ByteReader r(section.subspan(kHeaderBytes + std::size_t{i} * kEntryBytes, kEntryBytes));
    VertexAnimationPart part;
    part.part = r.u16();
    const std::uint32_t stride = r.u16();
    const std::uint32_t vertices = r.u16();
    if (r.u16() != vertices) return Result::failure("an entry's two vertex counts differ");
    const std::uint32_t positionsAt = r.u32(), normalsAt = r.u32(), keysAt = r.u32(), keyCount = r.u32();
    if (part.part >= vertexCountOf.size() || vertexCountOf[part.part] != vertices) return Result::failure("entry " + std::to_string(i) + " does not match the vertex count of part " + std::to_string(part.part));
    part.vertexCount = vertices;
    part.frames = keyCount == 0 ? 1 : keyCount;
    const std::size_t block = std::size_t{vertices} * 6;
    if (stride < block || stride % 16 != 0) return Result::failure("entry " + std::to_string(i) + "'s stride is not a block of vertices");
    if (keyCount != 0) {
      if (!inside(keysAt, std::size_t{keyCount} * 2, section.size())) return Result::failure("the key table passes the end of the section");
      for (std::uint32_t k = 0; k < keyCount; ++k) {
        core::ByteReader kr(section.subspan(keysAt + std::size_t{k} * 2, 2));
        part.keys.push_back(kr.u16());
        if (k != 0 && part.keys[k] <= part.keys[k - 1]) return Result::failure("the keys do not rise");
      }
    }
    for (std::uint32_t f = 0; f < part.frames; ++f) {
      const std::size_t pAt = positionsAt + std::size_t{f} * stride, nAt = normalsAt + std::size_t{f} * stride;
      if (!inside(pAt, block, section.size()) || !inside(nAt, block, section.size())) return Result::failure("frame " + std::to_string(f) + " of entry " + std::to_string(i) + " passes the end of the section");
      for (std::uint32_t v = 0; v < vertices; ++v) {
        core::ByteReader p(section.subspan(pAt + std::size_t{v} * 6, 6)), n(section.subspan(nAt + std::size_t{v} * 6, 6));
        part.positions.push_back({static_cast<std::int16_t>(p.u16()), static_cast<std::int16_t>(p.u16()), static_cast<std::int16_t>(p.u16())});
        part.normals.push_back({static_cast<std::int16_t>(n.u16()), static_cast<std::int16_t>(n.u16()), static_cast<std::int16_t>(n.u16())});
      }
    }
    set.parts.push_back(std::move(part));
  }
  return Result::success(std::move(set));
}

core::Outcome<RotationTrack> readRotationTrack(std::span<const std::uint8_t> section, std::uint32_t bones) {
  using Result = core::Outcome<RotationTrack>;
  core::ByteReader head(section);
  RotationTrack track;
  track.bones = head.u16();
  track.frames = head.u16();
  if (!head.ok() || track.bones != bones || track.frames == 0) return Result::failure("a rotation track of " + std::to_string(track.bones) + " bones and " + std::to_string(track.frames) + " frames, not " + std::to_string(bones) + " bones");
  const std::size_t data = std::size_t{track.bones} * track.frames * 6;
  if (section.size() != aligned(kRotationHeaderBytes + data)) return Result::failure("the track's size is not its header and " + std::to_string(data) + " bytes of angles, padded to 16");
  core::ByteReader r(section.subspan(kRotationHeaderBytes));
  track.angles.resize(std::size_t{track.bones} * track.frames);
  for (auto& a : track.angles) a = {static_cast<std::int16_t>(r.u16()), static_cast<std::int16_t>(r.u16()), static_cast<std::int16_t>(r.u16())};
  return Result::success(std::move(track));
}

core::Outcome<TranslationTrack> readTranslationTrack(std::span<const std::uint8_t> section, std::uint32_t entries) {
  using Result = core::Outcome<TranslationTrack>;
  core::ByteReader head(section);
  TranslationTrack track;
  track.entries = head.u16();
  track.frames = head.u16();
  if (!head.ok() || track.entries != entries || track.frames == 0) return Result::failure("a translation track of " + std::to_string(track.entries) + " entries and " + std::to_string(track.frames) + " frames, not " + std::to_string(entries) + " entries");
  const std::size_t data = std::size_t{track.entries} * track.frames * 16;
  if (section.size() != kTrackHeaderBytes + data) return Result::failure("the track's size is not its header and " + std::to_string(data) + " bytes of offsets");
  core::ByteReader r(section.subspan(kTrackHeaderBytes));
  track.offsets.resize(std::size_t{track.entries} * track.frames);
  for (auto& o : track.offsets) {
    for (float& f : o) f = std::bit_cast<float>(r.u32());
    for (const float f : o) {
      if (!std::isfinite(f)) return Result::failure("an offset is not finite");
    }
  }
  return Result::success(std::move(track));
}

core::Outcome<std::vector<std::array<float, 4>>> readRestOffsets(std::span<const std::uint8_t> section, std::uint32_t bones) {
  using Result = core::Outcome<std::vector<std::array<float, 4>>>;
  core::ByteReader head(section);
  if (head.u16() != bones || section.size() != kTrackHeaderBytes + std::size_t{bones} * 16) return Result::failure("not a rest-offset section of " + std::to_string(bones) + " bones");
  core::ByteReader r(section.subspan(kTrackHeaderBytes));
  std::vector<std::array<float, 4>> out(bones);
  for (auto& o : out) {
    for (float& f : o) f = std::bit_cast<float>(r.u32());
    for (const float f : o) {
      if (!std::isfinite(f)) return Result::failure("an offset is not finite");
    }
  }
  return Result::success(std::move(out));
}

core::Outcome<CharacterHierarchy> readHierarchy(std::span<const std::uint8_t> section, std::uint32_t bones) {
  using Result = core::Outcome<CharacterHierarchy>;
  core::ByteReader head(section);
  if (head.u16() != bones || section.size() != aligned(kRotationHeaderBytes + std::size_t{bones} * 8)) return Result::failure("not a hierarchy section of " + std::to_string(bones) + " bones");
  core::ByteReader r(section.subspan(kRotationHeaderBytes));
  CharacterHierarchy out;
  out.parent.resize(bones);
  out.offsetFromTrack.resize(bones);
  for (std::uint32_t i = 0; i < bones; ++i) {
    const auto parent = static_cast<std::int16_t>(r.u16());
    if (parent >= static_cast<std::int32_t>(i)) return Result::failure("bone " + std::to_string(i) + " has a parent that is not an earlier bone");
    out.parent[i] = parent < 0 ? std::int16_t{-1} : parent;
  }
  for (std::uint32_t i = 0; i < bones; ++i) {
    const std::uint16_t flag = r.u16();
    if (flag > 1) return Result::failure("a bone's track flag is not 0 or 1");
    out.offsetFromTrack[i] = static_cast<std::uint8_t>(flag);
  }
  return Result::success(std::move(out));
}

core::Outcome<CinematicCharacter> readCinematicCharacter(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<CinematicCharacter>;
  const auto count = r5PackSectionCount(pack);
  if (!count.ok()) return Result::failure("the character pack: " + count.error);
  if (count.value != kCharacterPackSections) return Result::failure("the character pack holds " + std::to_string(count.value) + " sections, not " + std::to_string(kCharacterPackSections));
  CinematicCharacter out;
  const auto get = [&](std::uint32_t index, std::span<const std::uint8_t>& into) -> std::string {
    const auto s = r5PackSection(pack, index);
    if (!s.ok()) return "section " + std::to_string(index) + ": " + s.error;
    into = s.value;
    return {};
  };
  std::span<const std::uint8_t> s;
  const auto fail = [](const std::string& what, const std::string& error) { return Result::failure("section " + what + ": " + error); };
  if (const auto e = get(0, s); !e.empty()) return Result::failure(e);
  if (auto r = readCharacterParts(s, kCharacterBones); r.ok()) out.parts = std::move(r.value); else return fail("0", r.error);
  if (const auto g = readCharacterGeometry(s, out.parts); !g.ok()) return fail("0", g.error);
  if (auto h = readCharacterPartSetHeader(s); h.ok()) out.partSetHeader = h.value; else return fail("0", h.error);
  if (const auto e = get(1, s); !e.empty()) return Result::failure(e);
  if (auto h = readCharacterPartSetHeader(s); h.ok()) out.extraPartSetHeader = h.value; else return fail("1", h.error);
  if (auto r = readCharacterParts(s, kCharacterBones); r.ok()) out.extraParts = std::move(r.value); else return fail("1", r.error);
  if (const auto g = readCharacterGeometry(s, out.extraParts); !g.ok()) return fail("1", g.error);
  if (const auto e = get(kCharacterSkeletonHierarchy, s); !e.empty()) return Result::failure(e);
  if (auto r = readHierarchy(s, kCharacterBones); r.ok()) out.hierarchy = std::move(r.value); else return fail("0x24", r.error);
  if (const auto e = get(kCharacterRestOffsets, s); !e.empty()) return Result::failure(e);
  if (auto r = readRestOffsets(s, kCharacterBones); r.ok()) out.restOffsets = std::move(r.value); else return fail("0x25", r.error);
  if (const auto e = get(kCharacterRestOffsetsSecond, s); !e.empty()) return Result::failure(e);
  if (auto r = readRestOffsets(s, kCharacterBones); r.ok()) out.restOffsetsSecond = std::move(r.value); else return fail("0x26", r.error);
  std::vector<std::uint32_t> vertexCounts;
  for (const CharacterPart& part : out.parts) vertexCounts.push_back(static_cast<std::uint32_t>(part.positions.size()));
  for (std::uint32_t i = kMorphTargetFirst; i < kVertexAnimationFirst + kVertexAnimationSets; ++i) {
    if (const auto e = get(i, s); !e.empty()) return Result::failure(e);
    if (auto r = readVertexAnimationSet(s, vertexCounts); r.ok()) out.vertexAnimations.push_back(std::move(r.value)); else return fail(std::to_string(i), r.error);
  }
  for (std::uint32_t i = 0; i < kCharacterTracks; ++i) {
    if (const auto e = get(kCharacterFirstRotation + i, s); !e.empty()) return Result::failure(e);
    if (auto r = readRotationTrack(s, kCharacterBones); r.ok()) out.rotations.push_back(std::move(r.value)); else return fail(std::to_string(kCharacterFirstRotation + i), r.error);
    if (const auto e = get(kCharacterFirstTranslation + i, s); !e.empty()) return Result::failure(e);
    if (auto r = readTranslationTrack(s, 16); r.ok()) out.translations.push_back(std::move(r.value)); else return fail(std::to_string(kCharacterFirstTranslation + i), r.error);
    if (out.rotations[i].frames != out.translations[i].frames) return fail(std::to_string(kCharacterFirstRotation + i), "its frames differ from the translation track's");
  }
  if (const auto e = get(kCarRigHierarchy, s); !e.empty()) return Result::failure(e);
  if (auto r = readHierarchy(s, kCarRigBones); r.ok()) out.carHierarchy = std::move(r.value); else return fail("0x4D", r.error);
  if (const auto e = get(kCarRigHierarchy + 1, s); !e.empty()) return Result::failure(e);
  if (auto r = readRestOffsets(s, kCarRigBones); r.ok()) out.carRestOffsets = std::move(r.value); else return fail("0x4E", r.error);
  if (const auto e = get(kCarRigHierarchy + 2, s); !e.empty()) return Result::failure(e);
  if (auto r = readRestOffsets(s, kCarRigBones); r.ok()) out.carRestOffsetsSecond = std::move(r.value); else return fail("0x4F", r.error);
  for (std::uint32_t i = 0; i < kCarRigTracks; ++i) {
    if (const auto e = get(kCarRigFirstRotation + i, s); !e.empty()) return Result::failure(e);
    if (auto r = readRotationTrack(s, kCarRigBones); r.ok()) out.carRotations.push_back(std::move(r.value)); else return fail(std::to_string(kCarRigFirstRotation + i), r.error);
    if (const auto e = get(kCarRigFirstTranslation + i, s); !e.empty()) return Result::failure(e);
    if (auto r = readTranslationTrack(s, kCarRigBones); r.ok()) out.carTranslations.push_back(std::move(r.value)); else return fail(std::to_string(kCarRigFirstTranslation + i), r.error);
    if (out.carRotations[i].frames != out.carTranslations[i].frames) return fail(std::to_string(kCarRigFirstRotation + i), "its frames differ from the translation track's");
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::assets
