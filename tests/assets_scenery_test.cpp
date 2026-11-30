// The scenery objects' files (src/assets/scenery_events.h, scenery_pack.h) over made-up data: the table of events in an executable, the pack's table of entries (aliases, low bits, bounds) and the three lifts
// (skeleton, animation, rotation track) with their refusals. No byte of the game is in it; the real tables and pack are read by the disc test.
#include <array>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <span>
#include <utility>
#include <vector>

#include "assets/scenery_crop.h"
#include "assets/scenery_events.h"
#include "assets/scenery_models.h"
#include "assets/scenery_pack.h"
#include "check.h"
#include "load_test_support.h"
#include "scenery_test_support.h"

using namespace kamata;
using namespace kamata::assets;
using namespace kamata::scenery_test;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000, kTable = kProgram + 0x40;
constexpr float kInfinity = std::numeric_limits<float>::infinity();

ReleaseInfo release() {
  ReleaseInfo info;
  info.scenery.eventTables[2] = {kTable, kTable + 0x200, kTable + 0x400, kTable + 0x600};
  info.scenery.eventTables[3] = {kProgram + 0x2000, 0, 0, 0};   // a table outside the file's bytes
  return info;
}

void putEvent(std::vector<std::uint8_t>& bytes, std::size_t table, std::size_t n, std::array<int, 15> words) {
  for (std::size_t w = 0; w < 15; ++w) load_test::put(bytes, table + 2 + 30 * n + 2 * w, static_cast<std::uint16_t>(words[w]), 2);
}

ExecutableImage makeImage(int count, int secondType = 5) {
  std::vector<std::uint8_t> bytes(0x1000, 0);
  load_test::put(bytes, kTable - kProgram, static_cast<std::uint16_t>(count), 2);
  putEvent(bytes, kTable - kProgram, 0, {0x0FFF, -1, -1, -1, -1, -1, -1, -1, -1, 0, 32, 25, 1029, 1, 0});
  putEvent(bytes, kTable - kProgram, 1, {0x0F00, 760, 970, 0, 90, 1240, 1410, -1, -1, secondType, 130, 25, -2, 3, 1});
  load_test::put(bytes, kTable - kProgram + 0x200, 0, 2);   // the group's replay table is empty
  load_test::put(bytes, kTable - kProgram + 0x400, 65, 2);  // the reverse table holds a count no flag array can
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

void eventsReadAsTheWordsSay() {
  const ExecutableImage image = makeImage(2);
  const auto events = readSceneryEvents(image, release(), 2, false, false);
  CHECK(events.ok());
  if (!events.ok()) return;
  CHECK(events.value.size() == 2);
  const SceneryEventRecord& timed = events.value[0];
  CHECK(timed.courses == 0x0FFF && timed.nodes[0] == -1 && timed.type == 0 && timed.animation == 32 && timed.lightNodes[0] == 25 && timed.lightNodes[1] == 1029 && timed.lightNodes[2] == 1 && !timed.ranged);
  const SceneryEventRecord& ranged = events.value[1];
  CHECK(ranged.courses == 0x0F00 && ranged.nodes[0] == 760 && ranged.nodes[1] == 970 && ranged.nodes[5] == 1410 && ranged.type == 5 && ranged.animation == 130 && ranged.lightNodes[1] == -2 && ranged.ranged);
  const auto empty = readSceneryEvents(image, release(), 2, false, true);   // the replay's table of the same direction
  CHECK(empty.ok() && empty.value.empty());
}

void eventsRefuse() {
  const ExecutableImage image = makeImage(2);
  CHECK(!readSceneryEvents(image, release(), 7, false, false).ok());   // a group the release lacks
  CHECK(!readSceneryEvents(image, release(), 2, true, false).ok());    // more events than the game has flags
  CHECK(!readSceneryEvents(image, release(), 3, false, false).ok());   // a table outside the file's bytes
  CHECK(!readSceneryEvents(makeImage(2, 0x14), release(), 2, false, false).ok());   // a type the game does not name
  CHECK(!readSceneryEvents(makeImage(2, -1), release(), 2, false, false).ok());
  CHECK(!readSceneryEvents(makeImage(-1), release(), 2, false, false).ok());
  CHECK(readSceneryEvents(makeImage(2, 0x13), release(), 2, false, false).ok());
}

void packEntries() {
  // Entries 0 and 1 share entry 2's start (empty names for it); entry 3 starts with flag bits set; entry 4 is the last.
  const Bytes entryTwo = {1, 2, 3, 4, 5, 6, 7, 8}, entryThree = {9, 10, 11, 12}, entryFour = {13, 14};
  const Bytes bytes = pack({{}, {}, entryTwo, entryThree, entryFour}, {0, 0, 0, 3, 1});
  const auto parsed = SceneryPack::parse(bytes);
  CHECK(parsed.ok());
  if (!parsed.ok()) return;
  CHECK(parsed.value.entryCount() == 5);
  CHECK(parsed.value.entry(0).value.size() == 8 && parsed.value.entry(0).value[0] == 1 && parsed.value.entry(1).value.size() == 8);   // an empty name is the next real entry
  CHECK(parsed.value.entry(2).value.size() == 8 && parsed.value.entry(2).value[0] == 1);
  CHECK(parsed.value.entry(3).value.size() == 4 && parsed.value.entry(3).value[0] == 9);   // the low bits are not the offset
  CHECK(parsed.value.entry(4).value.size() == 4 && parsed.value.entry(4).value[0] == 13);  // the last entry ends with the pack (its padding is part of it)
  CHECK(!parsed.value.entry(5).ok());
  CHECK(!SceneryPack::parse(Bytes{5, 0, 0, 0, 8, 0}).ok());             // shorter than its table
  Bytes outside = pack({entryTwo});
  outside[4] = 0xF0;                                                     // a start past the pack
  CHECK(!SceneryPack::parse(outside).ok());
}

// Entry 0 the hierarchy, 1 the rest pose, 2 and 3 the tracks of an animation, 4 a rotation track.
Bytes samplePack() {
  return pack({hierarchy({-1, 0, 1}, {1, 0, 1}), restPose({{1, 2, 3, 1}, {4, 5, 6, 1}, {7, 8, 9, 1}}), rotationTrack(2, 2, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}),
               translationTrack(2, 2, {0.5f, 1.5f, -2.0f}, 0.25f, {1, -2, 3, 4, -5, 6, 7, 8, 9, -10, -11, -12}), rotationTrack(3, 1, {1, 2, 3, 4, 5, 6, 7, 8, 9})});
}

void skeletonLift() {
  const Bytes bytes = samplePack();
  const auto whole = SceneryPack::parse(bytes);
  CHECK(whole.ok());
  const auto skeleton = liftScenerySkeleton(whole.value, 0);
  CHECK(skeleton.ok());
  if (!skeleton.ok()) return;
  CHECK(skeleton.value.bones.size() == 3);
  CHECK(skeleton.value.bones[0].parent == -1 && skeleton.value.bones[1].parent == 0 && skeleton.value.bones[2].parent == 1);
  CHECK(skeleton.value.bones[0].translated && !skeleton.value.bones[1].translated && skeleton.value.bones[2].translated);
  CHECK(skeleton.value.bones[1].rest[0] == 4 && skeleton.value.bones[2].rest[2] == 9 && skeleton.value.bones[2].rest[3] == 1);

  const auto liftOf = [](const Bytes& hierarchyEntry, const Bytes& rest) {
    const Bytes bytes = pack({hierarchyEntry, rest});
    const auto parsed = SceneryPack::parse(bytes);
    return liftScenerySkeleton(parsed.value, 0).ok();
  };
  const Bytes rest = restPose({{0, 0, 0, 1}, {0, 0, 0, 1}});
  CHECK(liftOf(hierarchy({-1, 0}, {0, 0}), rest));
  CHECK(!liftOf(hierarchy({}, {}), rest));                                       // no bones
  CHECK(!liftOf(hierarchy({-1, -1, -1, -1, -1, -1, -1, -1, -1}, {0, 0, 0, 0, 0, 0, 0, 0, 0}), rest));   // more than a pool object has room for
  CHECK(!liftOf(hierarchy({-1, 1}, {0, 0}), rest));                              // a parent that is not lower
  CHECK(!liftOf(hierarchy({-1, -2}, {0, 0}), rest));
  CHECK(!liftOf(hierarchy({-1, 0, 0}, {}), restPose({{0, 0, 0, 1}, {0, 0, 0, 1}, {0, 0, 0, 1}})));   // a hierarchy with no flags, shorter than its count says
  CHECK(!liftOf(hierarchy({-1, 0}, {0, 0}), restPose({{0, 0, 0, 1}})));          // a rest pose with a bone too few
  CHECK(!liftOf(hierarchy({-1, 0}, {0, 0}), restPose({{0, 0, 0, 1}, {0, kInfinity, 0, 1}})));   // a float that is infinite
  CHECK(!liftScenerySkeleton(whole.value, 4).ok());                               // the rest pose entry is past the pack
}

void animationLift() {
  const Bytes bytes = samplePack();
  const auto whole = SceneryPack::parse(bytes);
  const auto animation = liftSceneryAnimation(whole.value, 2);
  CHECK(animation.ok());
  if (!animation.ok()) return;
  const SceneryAnimation& a = animation.value;
  CHECK(a.rotation.bones == 2 && a.rotation.frames == 2 && a.rotation.words.size() == 12 && a.rotation.words[11] == 12);
  CHECK(a.translation.triples == 2 && a.translation.frames == 2 && a.translation.words.size() == 12 && a.translation.words[1] == -2 && a.translation.words[11] == -12);
  CHECK(a.translation.base[0] == 0.5f && a.translation.base[1] == 1.5f && a.translation.base[2] == -2.0f && a.translation.scale == 0.25f);
  const auto track = liftSceneryRotationTrack(whole.value, 4);
  CHECK(track.ok() && track.value.bones == 3 && track.value.frames == 1 && track.value.words.size() == 9);

  const auto animationOf = [](const Bytes& rotation, const Bytes& translation) {
    const Bytes bytes = pack({rotation, translation});
    const auto parsed = SceneryPack::parse(bytes);
    return liftSceneryAnimation(parsed.value, 0).ok();
  };
  const Bytes rotation = rotationTrack(1, 2, {1, 2, 3, 4, 5, 6});
  const Bytes translation = translationTrack(1, 2, {0, 0, 0}, 1.0f, {1, 2, 3, 4, 5, 6});
  CHECK(animationOf(rotation, translation));
  CHECK(!animationOf(rotationTrack(1, 3, {1, 2, 3, 4, 5, 6, 7, 8, 9}), translation));       // the frame counts differ
  CHECK(!animationOf(rotationTrack(1, 0, {}), translationTrack(1, 0, {0, 0, 0}, 1.0f, {})));  // no frames
  CHECK(!animationOf(rotationTrack(1, 2, {1, 2, 3, 4}), translation));                    // a rotation track too short for its frames
  CHECK(!animationOf(rotation, translationTrack(1, 2, {0, 0, 0}, 1.0f, {1, 2, 3, 4})));    // a translation track too short
  CHECK(!animationOf(rotation, translationTrack(1, 2, {0, 0, 0}, kInfinity, {1, 2, 3, 4, 5, 6})));   // a scale that is infinite
  CHECK(!animationOf(Bytes{1, 0}, translation));                                              // shorter than its header
}

// The models and pictures of the types (scenery_models.h): what the lift refuses before it reads a picture. The real part set and chains are lifted by the disc test.
void modelsRefuse() {
  const auto liftOf = [](const Bytes& entryZero, std::vector<SceneryTypeRequest> types) {
    const Bytes bytes = pack({entryZero});
    const auto parsed = SceneryPack::parse(bytes);
    CHECK(parsed.ok());
    return liftScenery(parsed.value, types, 1);
  };
  const SceneryTypeRequest five{5, 0x14, 1, 6, true}, three{3, 0x10, 1, 4, true};
  const auto none = liftOf(Bytes{0, 0, 0, 0}, {});
  CHECK(none.ok() && none.value.parts.empty() && none.value.types.empty());   // a race with no events reads nothing
  const auto empty = liftOf(Bytes{0, 0, 0, 0}, {five});
  CHECK(!empty.ok() && empty.error.find("part set") != std::string::npos);   // entry 0 holds no part
  const Bytes tooMany = {129, 0, 0, 0};
  const auto many = liftOf(tooMany, {five});
  CHECK(!many.ok() && many.error.find("129 parts") != std::string::npos);    // the limit is the part set's own (128: the scenery's set has 75)
  const auto unordered = liftOf(Bytes{0, 0, 0, 0}, {five, three});
  CHECK(!unordered.ok() && unordered.error.find("ascending") != std::string::npos);
  const Bytes bytes = pack({Bytes{0, 0, 0, 0}});
  const auto parsed = SceneryPack::parse(bytes);
  CHECK(!checkSceneryTextures(parsed.value, std::vector<SceneryTypeRequest>{five, three}).ok());   // the check asks the same of its types
  CHECK(!liftScenery(SceneryPack{}, std::vector<SceneryTypeRequest>{five}, 1).ok());              // an empty pack has no entry 0
  const auto overlapping = liftOf(Bytes{0, 0, 0, 0}, {SceneryTypeRequest{3, 0x10, 2, 4, true}, SceneryTypeRequest{5, 0x11, 1, 6, true}});
  CHECK(!overlapping.ok() && overlapping.error.find("the same part") != std::string::npos);        // a part of two types would have its coordinates moved twice
}

// The cut of D528 over made-up data: the rectangle some draw samples, one texel more on each side (kept inside the key), the picture's rows of it, and the coordinates over it.
geometry::TextureUse use(std::uint32_t width, std::uint32_t height, std::initializer_list<std::pair<std::uint32_t, std::uint32_t>> sampled) {
  geometry::TextureUse u;
  u.width = width;
  u.height = height;
  u.sampled.assign((std::size_t{width} * height + 63) / 64, 0);
  for (const auto& [x, y] : sampled) u.sampled[(std::size_t{y} * width + x) / 64] |= std::uint64_t{1} << ((std::size_t{y} * width + x) % 64);
  return u;
}

void cropOfATexture() {
  // Two keys of 8 x 4 texels: (3, 1) is sampled in one and (4, 2) in the other, so the rectangle is x 3 to 4, y 1 to 2, and one texel more each way.
  const std::vector<geometry::TextureUse> uses = {use(8, 4, {{3, 1}}), use(8, 4, {{4, 2}})};
  const auto box = sampledRectangle(uses);
  CHECK(box.ok() && box.value.x0 == 2 && box.value.y0 == 0 && box.value.x1 == 6 && box.value.y1 == 4 && box.value.width() == 4 && box.value.height() == 4);
  const auto corner = sampledRectangle(std::vector<geometry::TextureUse>{use(8, 4, {{0, 0}, {7, 3}})});
  CHECK(corner.ok() && corner.value.x0 == 0 && corner.value.y0 == 0 && corner.value.x1 == 8 && corner.value.y1 == 4);   // the margin stays inside the key
  CHECK(!sampledRectangle(std::vector<geometry::TextureUse>{use(8, 4, {})}).ok());                                       // no texel sampled
  CHECK(!sampledRectangle(std::vector<geometry::TextureUse>{use(8, 4, {{1, 1}}), use(8, 8, {{1, 1}})}).ok());           // keys of two sizes
  geometry::TextureUse mipped = use(8, 4, {{1, 1}});
  mipped.extraLevels = 1;
  CHECK(!sampledRectangle(std::vector<geometry::TextureUse>{mipped}).ok());                                              // a texture with mip levels
  CHECK(!sampledRectangle({}).ok());

  // The picture is the rectangle's rows of the key's indices, through the palette.
  CpuTexture texture;
  texture.width = 8;
  texture.height = 4;
  texture.indexed = true;
  for (std::uint32_t i = 0; i < 32; ++i) texture.indices.push_back(static_cast<std::uint8_t>(i));
  for (std::uint32_t i = 0; i < 32; ++i) texture.palette[i] = 0x80000000u | i;   // opaque (alpha 0x80), red channel the index
  const RenderTexture cut = croppedPicture(texture, box.value);
  CHECK(cut.width == 4 && cut.height == 4 && cut.levels.size() == 1 && cut.levels[0].size() == 16);
  CHECK((cut.levels[0][0] & 0xFF) == 2 && (cut.levels[0][3] & 0xFF) == 5 && (cut.levels[0][4] & 0xFF) == 10 && (cut.levels[0][15] & 0xFF) == 29);   // x 2 to 5 of each row: 2..5, 10..13, ..., 26..29

  // The coordinates: over the key 8 x 4 a vertex at (0.5, 0.25) is the texel (4, 1); over the rectangle (x 2 to 6, y 0 to 4) that is (4 - 2) / 4 and (1 - 0) / 4.
  geometry::CarPart part;
  geometry::CarVertex vertex{};
  vertex.uv[0] = 0.5f;
  vertex.uv[1] = 0.25f;
  part.mesh.vertices = {vertex};
  moveTextureCoordinates(std::span<geometry::CarPart>(&part, 1), 8, 4, box.value);
  CHECK(part.mesh.vertices[0].uv[0] == 0.5f && part.mesh.vertices[0].uv[1] == 0.25f);
  geometry::CarPart second = part;
  second.mesh.vertices[0].uv[0] = 1.0f;   // the key's right edge: (8 - 2) / 4
  second.mesh.vertices[0].uv[1] = 0.0f;
  moveTextureCoordinates(std::span<geometry::CarPart>(&second, 1), 8, 4, box.value);
  CHECK(second.mesh.vertices[0].uv[0] == 1.5f && second.mesh.vertices[0].uv[1] == 0.0f);
}

}  // namespace

int main() {
  eventsReadAsTheWordsSay();
  eventsRefuse();
  packEntries();
  skeletonLift();
  animationLift();
  modelsRefuse();
  cropOfATexture();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("ok\n");
  return 0;
}
