#pragma once
// The cinematic's character, read from entry 897 (docs/formats/CINEMATIC.md 7): its parts (sections 0 and 1), the skeleton's records and the animation tracks (sections 0x24 to 0x6B). Converted to plain
// structures at load: nothing is kept in the game's quad-word packing. What is read and checked is the structure the study found and this reader asserts on the disc (counts, the ranges of every pool, the skin
// groups' tiling, the vertex sums, the normals' length, the tracks' sizes); what is not (the strips, the weights, the vertex-animation sets, the units) is named in the format page.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"
#include "core/status.h"

namespace kamata::assets {

inline constexpr std::uint32_t kCharacterBones = 64;
inline constexpr std::uint32_t kCarRigBones = 10;
inline constexpr std::uint32_t kCharacterTracks = 19;    // rotations 0x27 to 0x39 and translations 0x3A to 0x4C
inline constexpr std::uint32_t kCarRigTracks = 14;       // rotations 0x50 to 0x5D and translations 0x5E to 0x6B
inline constexpr std::uint32_t kCharacterFirstRotation = 0x27;
inline constexpr std::uint32_t kCharacterFirstTranslation = 0x3A;
inline constexpr std::uint32_t kCharacterSkeletonHierarchy = 0x24;   // 64 records of four halfwords (meaning not read)
inline constexpr std::uint32_t kCharacterRestOffsets = 0x25;         // 64 vec4: the bones' offsets in the rest pose
inline constexpr std::uint32_t kCharacterRestOffsetsSecond = 0x26;
inline constexpr std::uint32_t kCarRigHierarchy = 0x4D;              // the car rigs' skeleton: 10 bones, in the same three forms (0x4D, 0x4E, 0x4F)
inline constexpr std::uint32_t kCarRigFirstRotation = 0x50;
inline constexpr std::uint32_t kCarRigFirstTranslation = 0x5E;
inline constexpr std::uint32_t kVertexAnimationFirst = 0x1A;         // the ten baked vertex-animation sets, 0x1A to 0x23
inline constexpr std::uint32_t kCharacterRigidBone = 3;              // the bone every rigid part follows (docs/formats/CINEMATIC.md 7.1.4)
inline constexpr std::uint32_t kShadowRigidBone = 0;                 // the bone a run of the shadow's part that is rigid would follow (its part has skin groups: the game's loop leaves bone 0)
inline constexpr std::uint32_t kMorphTargetFirst = 4;               // 22 one-frame sets (4 to 25), the targets of the morph phases
inline constexpr std::uint32_t kVertexAnimationSets = 10;

// One skin group of a skinned part: the vertices that share a set of up to four bones (0xFFFF: no bone) and their count. `weightsOffset` is the offset of the group's weights (four bytes a vertex) from the start of the
// part set's section; `blockOffset` the offset of its positions (and its normals) from the part's pools.
struct CharacterSkinGroup {
  std::array<std::uint16_t, 4> bones{};
  std::uint32_t vertexCount = 0;
  std::uint32_t blockOffset = 0;
  std::uint32_t weightsOffset = 0;
};

// One vertex of a strip, as the game's packet builder (0x22D810) reads it: `position` indexes the part's positions, `normal` its lit colours and environment texture coordinates (the part's vertices, in group order), `texcoord`
// the part's texture-coordinate table. `flags` is the record's first halfword: in a strip's first record the vertex count, in the last record of the last strip of a batch (one packet) the sign bit.
struct CharacterStripRecord {
  std::uint16_t flags = 0;
  std::uint16_t position = 0, normal = 0, texcoord = 0;
};
struct CharacterStrip {
  std::vector<CharacterStripRecord> records;   // a triangle strip
  bool endsBatch = false;                      // the last record has the sign bit: the packet is sent after this strip
};

// One part: `skinned` parts have skin groups; the others (the first 34 of section 0 are skinned, the last 10 rigid) hold their vertices in one run. Positions are the file's 16-bit integers (the unit is not read), normals
// are unit vectors (the file's 16-bit integers over 4,096). The vertices are in the groups' order for a skinned part.
struct CharacterPart {
  bool skinned = false;
  std::array<std::uint16_t, 4> counts{};   // four counts of the part record (halfwords 1 to 4: strips or packets; the meaning is not read)
  std::vector<CharacterSkinGroup> groups;
  std::vector<std::array<std::int16_t, 3>> positions;
  std::vector<std::array<float, 3>> normals;
  // Offsets (from the section) of the strips and of the texture-coordinate table, and the texture register (TEX0) the part draws with. Read by `readCharacterParts`; the data they name by `readCharacterGeometry`.
  std::uint32_t stripOffset = 0, texcoordOffset = 0;
  std::uint64_t tex0 = 0;
  // Filled by `readCharacterGeometry`: the skinned part's weights (four bytes a vertex, in the groups' order, not normalised: the sums are 252 to 255), the strips (`counts[1]` of them, in `counts[2]` batches), the texture
  // coordinates (`counts[3]` pairs of 12.4 fixed-point values, in texels: u then v) and the part's texture register decoded.
  std::vector<std::array<std::uint8_t, 4>> weights;
  std::vector<CharacterStrip> strips;
  std::vector<std::array<std::uint32_t, 2>> texcoords;
};

// The fields of a texture register (TEX0): where the picture is in the picture memory, its size, its palette.
struct CharacterTexture {
  std::uint32_t pictureBlock = 0, bufferWidth = 0, format = 0, widthLog2 = 0, heightLog2 = 0;
  std::uint32_t paletteBlock = 0, paletteFormat = 0;
  bool hasAlpha = false;   // TCC
};
CharacterTexture decodeTexture(std::uint64_t tex0);

// The header of a part set (sections 0 and 1): the scale of its positions (a float at +8; the hash the study named is this and the next word) and the second scale (+0xC).
struct CharacterPartSetHeader {
  float positionScale = 0.0f;
  float morphScale = 0.0f;
};
core::Outcome<CharacterPartSetHeader> readCharacterPartSetHeader(std::span<const std::uint8_t> section);

// Reads the strips, texture coordinates and weights of the parts of `section` into `parts` (already read from it by `readCharacterParts`). Refuses a strip that passes the pool, a record whose indices are beyond the part's
// vertices or texture coordinates, a strip count that is not `counts[1]`, a batch count that is not `counts[2]` and weights that do not sum to 252 to 255.
core::Status readCharacterGeometry(std::span<const std::uint8_t> section, std::vector<CharacterPart>& parts);

// The parts of a section of the form of sections 0 and 1 of the pack. Refuses a header that is not that form, a pool outside the section, skin groups that do not tile the table after the part records, a bone beyond
// `bones`, a vertex sum that does not equal the part's count and a normal that is not of unit length to 5e-3.
core::Outcome<std::vector<CharacterPart>> readCharacterParts(std::span<const std::uint8_t> section, std::uint32_t bones);

// A rotation track (sections 0x27 to 0x39, 0x50 to 0x5D): for each frame and bone three 16-bit integers: an angle of `value * 2 pi / 65,536`, the value taken as unsigned (0x230658). A translation track (0x3A to 0x4C, 0x5E to 0x6B): for each frame and each of
// its entries four floats.
struct RotationTrack {
  std::uint32_t bones = 0, frames = 0;
  std::vector<std::array<std::int16_t, 3>> angles;   // frames * bones, frame-major
};
struct TranslationTrack {
  std::uint32_t entries = 0, frames = 0;
  std::vector<std::array<float, 4>> offsets;         // frames * entries, frame-major
};
// The data starts at +8 in every rotation track (0x230658 for the character, 0x230CC0 for the car rigs); the section is padded to 16.
core::Outcome<RotationTrack> readRotationTrack(std::span<const std::uint8_t> section, std::uint32_t bones);
core::Outcome<TranslationTrack> readTranslationTrack(std::span<const std::uint8_t> section, std::uint32_t entries);

// A rig's rest offsets (a section of 16 bytes and `bones` vec4) and its hierarchy: a section of 8 bytes (the bone count first), then for each bone its parent (-1: none) and a flag (1: the bone's offset comes from the
// translation track, in the order of the flags; 0: it keeps its rest offset) as halfwords, then arrays the game's evaluator does not read (0x230658, 0x230200; padded to 16).
struct CharacterHierarchy {
  std::vector<std::int16_t> parent;
  std::vector<std::uint8_t> offsetFromTrack;
};
core::Outcome<std::vector<std::array<float, 4>>> readRestOffsets(std::span<const std::uint8_t> section, std::uint32_t bones);
core::Outcome<CharacterHierarchy> readHierarchy(std::span<const std::uint8_t> section, std::uint32_t bones);

// One part's baked vertex animation: for each key frame the positions and normals of all the part's vertices (in the groups' order for a skinned part). `keys` are the ticks the key frames fall on (empty for a set of one
// frame: the expression sets of sections 4 to 25).
struct VertexAnimationPart {
  std::uint16_t part = 0;
  std::uint32_t vertexCount = 0;
  std::vector<std::uint16_t> keys;
  std::vector<std::array<std::int16_t, 3>> positions;   // frames x vertexCount, frame-major
  std::vector<std::array<std::int16_t, 3>> normals;     // the file's integers: over 4,096 they are the normals
  std::uint32_t frames = 0;
};
// A vertex-animation set (sections 4 to 35, an "FZ" head): `scale` multiplies the positions, `firstCounter` and `lastCounter` bound the counter the playback runs through (0x231F80), and the entries are the parts it moves.
struct VertexAnimationSet {
  float scale = 0.0f;
  std::uint16_t firstCounter = 0, lastCounter = 0;
  std::vector<VertexAnimationPart> parts;
};
// `parts` is the part count of the character (the entries name parts of it) and `vertexCountOf` its vertex counts.
core::Outcome<VertexAnimationSet> readVertexAnimationSet(std::span<const std::uint8_t> section, std::span<const std::uint32_t> vertexCountOf);

struct CinematicCharacter {
  CharacterPartSetHeader partSetHeader;   // section 0's scales
  CharacterPartSetHeader extraPartSetHeader;   // section 1's: the shadow part's own scale (the shadow record's +0xA720)
  std::vector<CharacterPart> parts;       // section 0: 44 parts, 34 skinned then 10 rigid
  std::vector<CharacterPart> extraParts;  // section 1: one more skinned part
  CharacterHierarchy hierarchy;   // section 0x24
  std::vector<std::array<float, 4>> restOffsets, restOffsetsSecond;   // 0x25, 0x26
  std::vector<VertexAnimationSet> vertexAnimations;   // 32: sections 4 to 35 (4 to 25: one frame each, the morph targets; 26 to 35: the ten baked animations)
  std::vector<RotationTrack> rotations;        // 19, sections 0x27 to 0x39
  std::vector<TranslationTrack> translations;  // 19, 0x3A to 0x4C (16 entries)
  CharacterHierarchy carHierarchy;   // section 0x4D
  std::vector<std::array<float, 4>> carRestOffsets, carRestOffsetsSecond;   // 0x4E, 0x4F
  std::vector<RotationTrack> carRotations;        // 14, 0x50 to 0x5D (10 bones)
  std::vector<TranslationTrack> carTranslations;  // 14, 0x5E to 0x6B (10 entries)
};

// Reads everything above from the character pack (148 sections).
core::Outcome<CinematicCharacter> readCinematicCharacter(std::span<const std::uint8_t> pack);

}  // namespace kamata::assets
