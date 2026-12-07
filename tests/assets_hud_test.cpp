// The HUD's art over made-up data (docs/formats/HUD.md): which files a kind loads (the four tables of the executable and the release row's tail words), the sprite
// table's records, and reading a texture out of an image memory. No byte of the game is in it; the match against the game's own files is `kamatatool hud-art` over the
// user's disc (test assets_hud_disc).
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/hud/hud_fade_table.h"
#include "assets/hud/hud_files.h"
#include "assets/hud/hud_message.h"
#include "assets/hud/hud_sheets.h"
#include "assets/hud/hud_sweep.h"
#include "assets/hud/hud_font.h"
#include "assets/hud/map_marker_row.h"
#include "assets/hud/needle_file.h"
#include "assets/r5_pack.h"
#include "assets/release.h"
#include "assets/texture/gs_image_memory.h"
#include "assets/texture/indexed_readback.h"
#include "check.h"
#include "core/float_bits.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000;
constexpr std::uint32_t kSprites = kProgram + 0x100;
constexpr std::array<std::uint32_t, 4> kTables = {kProgram + 0x400, kProgram + 0x480, kProgram + 0x500, kProgram + 0x580};

const HudRelease kRelease{.spriteTable = kSprites, .spriteCount = 3, .kindTables = kTables, .kindTail = {{{-1, -1}, {7, 8}, {0x1E, 0x20}, {0x1F, 0x21}}},
                          .firstNeedleEntry = 683, .firstTachometerEntry = 694, .firstPanelEntry = 704, .revBandTable = kProgram + 0x600};

// Table `t` holds, for kind k, the word 100 * (t + 1) + k, except where a test overrides it; words 24 and 25 are not in the file (the release row has them).
ExecutableImage makeImage(std::int32_t needleOfKind3 = 3) {
  std::vector<std::uint8_t> bytes(0x800, 0);
  for (std::size_t t = 0; t < 4; ++t) {
    for (std::uint32_t k = 0; k < 28; ++k) load_test::put(bytes, kTables[t] - kProgram + 4 * k, static_cast<std::uint32_t>(100 * (t + 1) + k), 4);
  }
  load_test::put(bytes, kTables[0] - kProgram + 4 * 3, static_cast<std::uint32_t>(needleOfKind3), 4);
  for (std::uint32_t k = 0; k < 24; ++k) load_test::put(bytes, 0x600 + 4 * k, 6000 + k, 4);   // the red zones of the two-player tachometer
  for (std::uint32_t i = 0; i < 3; ++i) {
    const std::uint32_t at = kSprites - kProgram + 24 * i;
    load_test::put(bytes, at, 0x11111111u + i, 4);
    load_test::put(bytes, at + 4, 0x22222222u + i, 4);
    for (std::uint32_t f = 0; f < 6; ++f) load_test::put(bytes, at + 8 + 2 * f, i == 2 && f == 0 ? 0xFFFEu : 10 * (f + 1) + i, 2);  // sprite 2 has x = -2
  }
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

void testFiles() {
  const ExecutableImage image = makeImage();
  // A needle kind: the needle file from the first table, the panels from the third and the fourth (a table t holds 100 * (t + 1) + kind).
  const auto k0 = hudFilesOfKind(image, kRelease, 0);
  CHECK(k0.ok());
  CHECK(k0.value.firstIsNeedleFile() && k0.value.firstEntry == 683 + 100 && k0.value.panelEntries[0] == 704 + 300 && k0.value.panelEntries[1] == 704 + 400);
  // The game's own test: kinds 0 to 5 and 12 to 21 but 19 load a needle file, the others a tachometer file, from the second table.
  const auto k6 = hudFilesOfKind(image, kRelease, 6);
  CHECK(k6.ok() && !k6.value.firstIsNeedleFile() && k6.value.firstEntry == 694 + 200 + 6);
  const auto k11 = hudFilesOfKind(image, kRelease, 11);
  CHECK(k11.ok() && !k11.value.firstIsNeedleFile());
  const auto k12 = hudFilesOfKind(image, kRelease, 12);
  CHECK(k12.ok() && k12.value.firstIsNeedleFile() && k12.value.firstEntry == 683 + 100 + 12);
  const auto k19 = hudFilesOfKind(image, kRelease, 0x13);
  CHECK(k19.ok() && !k19.value.firstIsNeedleFile() && k19.value.firstEntry == 694 + 200 + 19);
  const auto k21 = hudFilesOfKind(image, kRelease, 21);
  CHECK(k21.ok() && k21.value.firstIsNeedleFile());
  // Words 24 and 25 come from the release row: kind 24 loads a tachometer file (the row's 7) and its panels from the row's 0x1E and 0x1F.
  const auto k24 = hudFilesOfKind(image, kRelease, 24);
  CHECK(k24.ok() && !k24.value.firstIsNeedleFile() && k24.value.firstEntry == 694 + 7 && k24.value.panelEntries[0] == 704 + 0x1E && k24.value.panelEntries[1] == 704 + 0x1F);
  // Words 26 and 27 are read from the executable again.
  const auto k26 = hudFilesOfKind(image, kRelease, 26);
  CHECK(k26.ok() && k26.value.firstEntry == 694 + 200 + 26 && k26.value.panelEntries[1] == 704 + 400 + 26);
  // A negative word is a kind with no file of that family; a kind past the tables is refused by name.
  const ExecutableImage none = makeImage(-1);
  const auto k3 = hudFilesOfKind(none, kRelease, 3);
  CHECK(!k3.ok() && k3.error.find("no file") != std::string::npos);
  CHECK(!hudFilesOfKind(image, kRelease, -1).ok());
  CHECK(!hudFilesOfKind(image, kRelease, kLargestHudKind + 2).ok());
  // The two-player kind (0x1B, K6 M4): the game forces it in race mode 6; its tachometer table word is -1 (no first file: the game loads a stray entry it never draws), the panels are the tables' own.
  const auto k27 = hudFilesOfKind(image, kRelease, kTwoPlayerHudKind);   // (the made-up table holds a word for it: the kind skips the first file anyway)
  CHECK(k27.ok() && !k27.value.hasFirstFile() && !k27.value.firstIsNeedleFile() && k27.value.panelEntries[0] == 704 + 300 + 27 && k27.value.panelEntries[1] == 704 + 400 + 27);
  CHECK(hudFilesOfKind(image, kRelease, 26).value.hasFirstFile());
  const auto bands = readHudRevBands(image, kRelease);
  CHECK(bands.ok() && bands.value[0] == 6000 && bands.value[23] == 6023 && bands.value[24] == 0x1B58 && bands.value[25] == 0x2134);   // the two words the function stores itself
}

// The kind of a car (`0x21AAB8`): `class * 3 + variant` under class 6, else `class + 12`; every kind of the 27 is drawn.
void testKindOfCar() {
  CHECK(hudKindOfCar(0, 0).ok() && hudKindOfCar(0, 0).value == 0);   // the owner's race's car
  CHECK(hudKindOfCar(0, 2).value == 2 && hudKindOfCar(1, 0).value == 3 && hudKindOfCar(5, 2).value == 17);
  CHECK(hudKindOfCar(6, 0).value == 18 && hudKindOfCar(6, 1).value == 18 && hudKindOfCar(14, 0).value == kLargestHudKind);   // a special car: the variant is not read
  CHECK(!hudKindOfCar(0, 3).ok() && !hudKindOfCar(-1, 0).ok() && !hudKindOfCar(0, -1).ok() && !hudKindOfCar(15, 0).ok());
  CHECK(hudKindOfCar(0, 3).error.find("variant 3") != std::string::npos);
}

// The palette-sweep gauges (`0x251E78` at `0x25204C`, formats/HUD.md 7): the kinds with a tachometer file, the sprite each takes and the alpha test's reference at the revs.
void testSweep() {
  for (std::int32_t kind = 0; kind <= kLargestHudKind; ++kind) CHECK(hasSweepGauge(kind) == !loadsNeedleFile(kind));   // the tachometer-file kinds are the sweep kinds
  CHECK(!hasSweepGauge(-1) && !hasSweepGauge(kTwoPlayerHudKind) && !hudSweepOf(0, 1000).ok() && !hudSweepOf(20, 1000).ok());
  const auto sweep = [](std::int32_t kind, std::int32_t revs) { return hudSweepOf(kind, revs).value; };
  // The sprite of each kind: 0xE1 plus 0 to 5 for kinds 6 to 11, then 6 to 11 for kinds 19 and 22 to 26.
  const std::int32_t sprites[][2] = {{6, 0}, {7, 1}, {8, 2}, {9, 3}, {10, 4}, {11, 5}, {19, 6}, {22, 7}, {23, 8}, {24, 9}, {25, 10}, {26, 11}};
  for (const auto& row : sprites) CHECK(sweep(row[0], 0).sprite == kFirstSweepSprite + row[1]);
  // The three stages of kinds 6 and 7: below 1000 revs `revs / 0x98 + 0x1F`, below 7000 `(revs - 1000) / 0x53 + 0x25`, then `(revs - 7000) / 0x69 + 0x6D` (the integer divisions truncate).
  CHECK(sweep(6, 0).reference == 0x1F && sweep(6, 999).reference == 0x25 && sweep(6, 1000).reference == 0x25 && sweep(6, 6999).reference == 0x25 + 5999 / 0x53 && sweep(6, 7000).reference == 0x6D && sweep(6, 9000).reference == 0x6D + 2000 / 0x69);
  CHECK(sweep(8, 2999).reference == 2999 / 0xA2 + 0x1F && sweep(8, 3000).reference == 0x32 && sweep(8, 8000).reference == 0x6D);
  // The two-stage kinds: the second stage starts where the first ends.
  CHECK(sweep(9, 6999).reference == 6999 / 0x7D + 0x1B && sweep(9, 7000).reference == 0x54 && sweep(11, 7999).reference == 7999 / 0x7D + 0x13 && sweep(11, 8000).reference == 0x54);
  CHECK(sweep(19, 9999).reference == 9999 / 0x5E && sweep(19, 10000).reference == 0x6A && sweep(22, 6749).reference == 6749 / 0x3E && sweep(22, 6750).reference == 0x6F);
  CHECK(sweep(23, 8000).reference == 0x44 && sweep(24, 7000).reference == 0x44 && sweep(26, 8000).reference == 0x44 + 1000 / 0x81 && sweep(25, 8499).reference == 8499 / 0x7D && sweep(25, 8500).reference == 0x44);
  CHECK(sweep(24, 5000).reference == sweep(26, 5000).reference && sweep(24, 9000).reference == sweep(26, 9000).reference);   // kinds 24 and 26 share their arithmetic
}

void testSprites() {
  const ExecutableImage image = makeImage();
  const auto sprites = readHudSprites(image, kRelease);
  CHECK(sprites.ok() && sprites.value.size() == 3);
  CHECK(sprites.value[1].texture == ((std::uint64_t{0x22222223} << 32) | 0x11111112));
  CHECK(sprites.value[1].x == 11 && sprites.value[1].y == 21 && sprites.value[1].u == 31 && sprites.value[1].v == 41 && sprites.value[1].width == 51 && sprites.value[1].height == 61);
  CHECK(sprites.value[2].x == -2);
  // A table the executable does not hold is refused, not read as zeros.
  HudRelease past = kRelease;
  past.spriteTable = kProgram + 0x7F0;
  CHECK(!readHudSprites(image, past).ok());
}

std::uint64_t texture(std::uint32_t base, std::uint32_t width64, std::uint32_t format, std::uint32_t widthLog2, std::uint32_t heightLog2, std::uint32_t paletteBase) {
  return std::uint64_t{base} | std::uint64_t{width64} << 14 | std::uint64_t{format} << 20 | std::uint64_t{widthLog2} << 26 | std::uint64_t{heightLog2} << 30 | std::uint64_t{paletteBase} << 37;
}

void testTexture() {
  gs::ImageMemory memory;
  const gs::PixelBuffer texels{0x100, 2, gs::PixelFormat::T4};
  for (std::uint32_t y = 0; y < 16; ++y) {
    for (std::uint32_t x = 0; x < 16; ++x) memory.write(texels, x, y, (x + y) & 15);
  }
  const gs::PixelBuffer palette{0x200, 1, gs::PixelFormat::Ct32};
  for (std::uint32_t entry = 0; entry < 16; ++entry) {
    const std::uint32_t slot = gs::paletteSlot(entry);
    memory.write(palette, slot & 15, slot >> 4, 0x80000000u | entry * 0x010203u);
  }
  const auto read = readHudTexture(memory, texture(0x100, 2, 20, 4, 4, 0x200));
  CHECK(read.ok());
  CHECK(read.value.width == 16 && read.value.height == 16 && read.value.indexed);
  CHECK(read.value.indices[3 * 16 + 5] == 8 && read.value.indices[15 * 16 + 15] == 14);
  CHECK(read.value.palette[5] == (0x80000000u | 5 * 0x010203u) && read.value.palette[15] == (0x80000000u | 15 * 0x010203u));
  // What this layer does not read is refused by name: a mode it has no reader for, a palette of the second layout, a texture wider than 1024, no buffer width.
  CHECK(!readHudTexture(memory, texture(0x100, 2, 2, 4, 4, 0x200)).ok());
  CHECK(!readHudTexture(memory, texture(0x100, 2, 20, 4, 4, 0x200) | std::uint64_t{1} << 55).ok());
  CHECK(!readHudTexture(memory, texture(0x100, 2, 20, 11, 4, 0x200)).ok());
  CHECK(!readHudTexture(memory, texture(0x100, 0, 20, 4, 4, 0x200)).ok());
}

void putU32(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}
void putU64(std::vector<std::uint8_t>& bytes, std::uint64_t value) {
  putU32(bytes, static_cast<std::uint32_t>(value));
  putU32(bytes, static_cast<std::uint32_t>(value >> 32));
}

void testPack() {
  // Three sections: a count, three offsets (16, 20, 20), the bytes 1 2 3 4, an empty section and the last one holding 5 6.
  std::vector<std::uint8_t> pack;
  putU32(pack, 3);
  putU32(pack, 16);
  putU32(pack, 20);
  putU32(pack, 20);
  pack.insert(pack.end(), {1, 2, 3, 4, 5, 6});
  const auto first = r5PackSection(pack, 0);
  CHECK(first.ok() && first.value.size() == 4 && first.value[0] == 1 && first.value[3] == 4);
  const auto empty = r5PackSection(pack, 1);
  CHECK(empty.ok() && empty.value.empty());
  const auto last = r5PackSection(pack, 2);
  CHECK(last.ok() && last.value.size() == 2 && last.value[1] == 6);
  CHECK(!r5PackSection(pack, 3).ok());                              // past the count
  CHECK(!r5PackSection(std::span<const std::uint8_t>(pack).first(3), 0).ok());  // shorter than the count
  CHECK(r5PackSectionCount(pack).ok() && r5PackSectionCount(pack).value == 3);
  CHECK(!r5PackSectionCount(std::span<const std::uint8_t>(pack).first(3)).ok());
  CHECK(!r5PackSection(std::span<const std::uint8_t>(pack).first(10), 0).ok());  // the offset table runs past the pack
  auto falling = pack;
  falling[8] = 8;  // the second offset falls below the first
  CHECK(!r5PackSection(falling, 0).ok());
  auto beyond = pack;
  beyond[12] = 99;  // the last offset lies past the pack
  CHECK(!r5PackSection(beyond, 2).ok());
}

// A pack whose section 1 is a chain that uploads an 8 x 8 block of 32-bit colour (texel i = 0x80000000 + i) at block 0x40.
void testCommonSheet() {
  std::vector<std::uint8_t> chain;
  const std::uint32_t quadwords = 1 + 4 + 1 + 16;
  putU32(chain, quadwords | 1u << 28);  // a "cnt" tag
  putU32(chain, 0);
  putU32(chain, 0);
  putU32(chain, 0x50000000u | quadwords);  // the direct transfer of the block's own quadwords
  putU64(chain, 4 | std::uint64_t{1} << 15 | std::uint64_t{1} << 60);  // a packed GIF block of four address-and-data writes
  putU64(chain, 0xE);
  const std::uint64_t writes[4][2] = {{std::uint64_t{0x40} << 32 | std::uint64_t{1} << 48, 0x50}, {0, 0x51}, {8 | std::uint64_t{8} << 32, 0x52}, {0, 0x53}};
  for (const auto& write : writes) {
    putU64(chain, write[0]);
    putU64(chain, write[1]);
  }
  putU64(chain, 16 | std::uint64_t{1} << 15 | std::uint64_t{2} << 58);  // an image block of 16 quadwords
  putU64(chain, 0);
  for (std::uint32_t i = 0; i < 64; ++i) putU32(chain, 0x80000000u + i);
  putU32(chain, 6u << 28);  // the "ret" tag
  putU32(chain, 0);
  putU32(chain, 0);
  putU32(chain, 0);
  std::vector<std::uint8_t> pack;
  putU32(pack, 2);
  putU32(pack, 12);
  putU32(pack, 12);
  pack.insert(pack.end(), chain.begin(), chain.end());
  gs::ImageMemory memory;
  const core::Status composed = playHudPackSection(pack, 1, memory);
  CHECK(composed.ok());
  const auto read = readHudTexture(memory, texture(0x40, 1, 0, 3, 3, 0));
  CHECK(read.ok() && read.value.colours.size() == 64);
  if (read.ok() && read.value.colours.size() == 64) CHECK(read.value.colours[0] == 0x80000000u && read.value.colours[9] == 0x80000009u && read.value.colours[63] == 0x8000003Fu);
  CHECK(!playHudPackSection(pack, 0, memory).ok());  // an empty section is no chain
  CHECK(!playHudPackSection(pack, 2, memory).ok());  // no such section
}

void putF32(std::vector<std::uint8_t>& out, float value) { putU32(out, core::floatToBits(value)); }
void putU16(std::vector<std::uint8_t>& out, std::uint32_t value) { for (int i = 0; i < 2; ++i) out.push_back(static_cast<std::uint8_t>(value >> (8 * i))); }

// A needle file: the header with the thresholds 1000 and 8000 and three slopes, a pack of `meshes` meshes at 0x30 (the first with `strips` strips of 3 and 2 vertices, the
// others empty sections after it).
std::vector<std::uint8_t> makeNeedleFile(std::uint32_t meshes = 1, std::uint32_t strips = 2) {
  std::vector<std::uint8_t> mesh;
  putU16(mesh, strips);
  putU16(mesh, 2);
  for (std::uint32_t strip = 0; strip < strips; ++strip) {
    const std::uint32_t count = 3 - strip;
    putU32(mesh, count);
    for (std::uint32_t v = 0; v < count; ++v) {
      putU16(mesh, 0xFFF0u + v);  // x = -16 + v
      putU16(mesh, 20 * strip + v);
      putU16(mesh, 0xFFD8u);  // z = -40
      putU16(mesh, strip);
    }
  }
  std::vector<std::uint8_t> file(0x10, 0);
  putU16(file, 1000);
  putU16(file, 8000);
  putU32(file, 8000);
  putF32(file, 0.5f);
  putF32(file, 0.25f);
  putF32(file, 0.125f);
  putU32(file, 0);
  putU32(file, 0);
  putU32(file, 0);
  const std::uint32_t first = 4 + 4 * meshes;
  putU32(file, meshes);  // 0x30: the pack
  for (std::uint32_t m = 0; m < meshes; ++m) putU32(file, m == 0 ? first : first + static_cast<std::uint32_t>(mesh.size()));
  file.insert(file.end(), mesh.begin(), mesh.end());
  return file;
}

void testNeedleFile() {
  const auto file = readHudNeedleFile(makeNeedleFile());
  CHECK(file.ok());
  if (file.ok()) {
    CHECK(file.value.rule.low == 1000 && file.value.rule.high == 8000);
    CHECK(file.value.rule.slopeAbove == 0.5f && file.value.rule.slopeMiddle == 0.25f && file.value.rule.slopeBelow == 0.125f);
    CHECK(file.value.strips.size() == 2 && file.value.strips[0].vertices.size() == 3 && file.value.strips[1].vertices.size() == 2);
    const HudNeedleVertex& v = file.value.strips[1].vertices[1];
    CHECK(v.x == -15 && v.y == 21 && v.z == -40 && v.colourIndex == 1);
  }
  const auto several = readHudNeedleFile(makeNeedleFile(3));
  CHECK(several.ok() && several.value.strips.size() == 2);  // only the first mesh is read
  CHECK(!readHudNeedleFile(makeNeedleFile(0)).ok());        // no mesh
  CHECK(!readHudNeedleFile(makeNeedleFile(1, 0)).ok());     // a mesh with no strip
  std::vector<std::uint8_t> cut = makeNeedleFile();
  cut.resize(cut.size() - 1);
  CHECK(!readHudNeedleFile(cut).ok());  // the last strip runs past the end
  std::vector<std::uint8_t> shortFile(0x20, 0);
  CHECK(!readHudNeedleFile(shortFile).ok());
  std::vector<std::uint8_t> badOffset = makeNeedleFile();
  badOffset[0x35] = 0xFF;  // the mesh offset is far past the file
  CHECK(!readHudNeedleFile(badOffset).ok());
  std::vector<std::uint8_t> falling = makeNeedleFile(2);
  falling[0x38] = 0;  // the second offset falls below the first
  CHECK(!readHudNeedleFile(falling).ok());
}

void testNeedleHub() {
  constexpr std::uint32_t kHubs = kProgram + 0x600;
  std::vector<std::uint8_t> bytes(0x800, 0);
  for (std::uint32_t k = 0; k < 28; ++k) {
    for (std::uint32_t w = 0; w < 4; ++w) {
      std::vector<std::uint8_t> word;
      putF32(word, static_cast<float>(100 * k + w));
      for (std::uint32_t b = 0; b < 4; ++b) bytes[kHubs - kProgram + 16 * k + 4 * w + b] = word[b];
    }
  }
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  HudRelease release = kRelease;
  release.needleHubTable = kHubs;
  HudFiles needleKind;
  needleKind.kind = 3;
  needleKind.first = FirstFile::Needle;
  const auto hub = readHudNeedleHub(image.value, release, needleKind);
  CHECK(hub.ok() && hub.value.x == 300.0f && hub.value.y == 301.0f && hub.value.scale == 302.0f);
  HudFiles tachometerKind;
  tachometerKind.kind = 6;
  CHECK(!readHudNeedleHub(image.value, release, tachometerKind).ok());  // a tachometer-file kind has no pointer hub
  needleKind.kind = 40;                                                 // a row outside the table is outside the image
  CHECK(!readHudNeedleHub(image.value, release, needleKind).ok());
}

void testMapMarkerRows() {
  constexpr std::uint32_t kRows = kProgram + 0x700;
  std::vector<std::uint8_t> bytes(0x800, 0);
  for (std::uint32_t k = 0; k < 7; ++k) {
    std::vector<std::uint8_t> row;
    putU32(row, 70 + k);
    putU32(row, 10 + k);
    putF32(row, 200.0f + static_cast<float>(k));
    for (std::uint32_t b = 0; b < 12; ++b) bytes[kRows - kProgram + 12 * k + b] = row[b];
  }
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  HudRelease release = kRelease;
  release.mapMarkerRows = kRows;
  release.mapMarkerRowCount = 7;
  const auto row = readHudMapMarkerRow(image.value, release, 2);
  CHECK(row.ok() && row.value.dx == 72 && row.value.dy == 12 && row.value.scale == 202.0f);
  CHECK(!readHudMapMarkerRow(image.value, release, 7).ok());   // past the table's rows
  release.mapMarkerRows = kRows + 0x80;                        // a table of zeros: a scale that is not positive
  CHECK(!readHudMapMarkerRow(image.value, release, 0).ok());
}

// The text routine's tables (hud.md 9.5): font 0x10 is slot 4 (ids under 0x15 take their number modulo 12), its row has the register and the grid's corner; the per-slot tables hold the cell and the advances.
void testFont() {
  constexpr std::uint32_t kTextures = kProgram + 0x100, kWidths = kProgram + 0x300, kHeights = kProgram + 0x320, kPerRow = kProgram + 0x340, kAdvances = kProgram + 0x400;
  std::vector<std::uint8_t> bytes(0x800, 0);
  const auto put = [&](std::uint32_t at, const std::vector<std::uint8_t>& data) { for (std::size_t i = 0; i < data.size(); ++i) bytes[at - kProgram + i] = data[i]; };
  std::vector<std::uint8_t> row;
  putU64(row, 0x2003DAA665421A80ull);
  putU16(row, 0);
  putU16(row, 240);
  putU16(row, 256);
  putU16(row, 160);
  put(kTextures + 16 * 0x10, row);
  std::vector<std::uint8_t> half;
  putU16(half, 20);
  put(kWidths + 2 * 4, half);
  put(kHeights + 2 * 4, half);
  std::vector<std::uint8_t> twelve;
  putU16(twelve, 12);
  put(kPerRow + 2 * 4, twelve);
  std::vector<std::uint8_t> advances(kFontCharacters);
  for (std::uint32_t c = 0; c < kFontCharacters; ++c) advances[c] = static_cast<std::uint8_t>(c + 1);
  put(kAdvances + kFontCharacters * 4, advances);
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
  CHECK(image.ok());
  HudRelease release = kRelease;
  release.fontTextures = kTextures;
  release.fontCellWidths = kWidths;
  release.fontCellHeights = kHeights;
  release.fontCellsPerRow = kPerRow;
  release.fontAdvances = kAdvances;
  const auto font = readHudFont(image.value, release, 0x10);
  CHECK(font.ok() && font.value.texture == 0x2003DAA665421A80ull && font.value.u == 0 && font.value.v == 240);
  CHECK(font.ok() && font.value.cellWidth == 20 && font.value.cellHeight == 20 && font.value.cellsPerRow == 12 && font.value.advance[0] == 1 && font.value.advance[0x5F] == 0x60);
  CHECK(!readHudFont(image.value, release, 0x65).ok());   // the routine's other branch
  CHECK(!readHudFont(image.value, release, 3).ok());      // a slot with no cells
}

}  // namespace

// The mesh text's data (hud_message.h, hud_fade_table.h) over a made-up executable and common pack: every glyph a single triangle of colour index 64.
std::vector<std::uint8_t> makeGlyphPack(std::uint32_t glyphs, std::uint32_t colourIndex) {
  std::vector<std::uint8_t> section;   // a pack of `glyphs` meshes
  std::vector<std::uint8_t> meshes;
  const std::uint32_t first = 4 + 4 * glyphs;
  putU32(section, glyphs);
  for (std::uint32_t g = 0; g < glyphs; ++g) {
    putU32(section, first + static_cast<std::uint32_t>(meshes.size()));
    putU16(meshes, 1);
    putU16(meshes, 0);
    putU32(meshes, 3);
    for (std::uint32_t v = 0; v < 3; ++v) {
      putU16(meshes, 16 * g + v);
      putU16(meshes, 0xFFF0u + v);
      putU16(meshes, 0);
      putU16(meshes, colourIndex);
    }
  }
  section.insert(section.end(), meshes.begin(), meshes.end());
  std::vector<std::uint8_t> pack;   // a pack of one section
  putU32(pack, 1);
  putU32(pack, 8);
  pack.insert(pack.end(), section.begin(), section.end());
  return pack;
}

void testMeshText() {
  constexpr std::uint32_t kAdvances = kProgram + 0x100, kText = kProgram + 0x300, kTimeUp = kProgram + 0x320, kScales = kProgram + 0x340, kFade = kProgram + 0x380, kCountdown = kProgram + 0x400, kGo = kProgram + 0x460;
  HudRelease release = kRelease;
  release.commonGlyphSection = 0;
  release.meshAdvances = kAdvances;
  release.messageText = kText;
  release.timeUpText = kTimeUp;
  release.messageScales = kScales;
  release.fadeRamp = kFade;
  release.countdownConstants = kCountdown;
  release.goText = kGo;
  const auto imageWith = [&](const std::string& text, std::int32_t fadeLast) {
    std::vector<std::uint8_t> bytes(0x800, 0);
    for (std::uint32_t i = 0; i < kMeshAdvances; ++i) {
      std::vector<std::uint8_t> word;
      putF32(word, static_cast<float>(10 + i));
      for (std::uint32_t b = 0; b < 4; ++b) bytes[kAdvances - kProgram + 4 * i + b] = word[b];
    }
    for (std::size_t i = 0; i < text.size(); ++i) bytes[kText - kProgram + i] = static_cast<std::uint8_t>(text[i]);
    const std::string timeUp = " UP";
    for (std::size_t i = 0; i < timeUp.size(); ++i) bytes[kTimeUp - kProgram + i] = static_cast<std::uint8_t>(timeUp[i]);
    for (std::uint32_t i = 0; i < kMessageScales; ++i) {
      std::vector<std::uint8_t> word;
      putF32(word, 1.0f + static_cast<float>(i));
      for (std::uint32_t b = 0; b < 4; ++b) bytes[kScales - kProgram + 4 * i + b] = word[b];
    }
    const std::string go = "  GO";
    for (std::size_t i = 0; i < go.size(); ++i) bytes[kGo - kProgram + i] = static_cast<std::uint8_t>(go[i]);
    for (std::uint32_t i = 0; i < kCountdownConstants; ++i) {   // the countdown's floats are 100 + i; the word 32 before the advance table is 7.5
      std::vector<std::uint8_t> word;
      putF32(word, 100.0f + static_cast<float>(i));
      for (std::uint32_t b = 0; b < 4; ++b) bytes[kCountdown - kProgram + 4 * i + b] = word[b];
    }
    std::vector<std::uint8_t> terminator;
    putF32(terminator, 7.5f);
    for (std::uint32_t b = 0; b < 4; ++b) bytes[kAdvances - 128 - kProgram + b] = terminator[b];
    for (std::uint32_t i = 0; i < kFadeSteps; ++i) load_test::put(bytes, kFade - kProgram + 4 * i, i + 1 == kFadeSteps ? static_cast<std::uint32_t>(fadeLast) : 10 * i, 4);
    auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, bytes}}));
    CHECK(image.ok());
    return std::move(image.value);
  };
  const ExecutableImage image = imageWith("AB  C", 200);

  const auto font = readHudMeshFont(makeGlyphPack(kMeshGlyphs, 64), image, release);
  CHECK(font.ok() && font.value.glyphs.size() == kMeshGlyphs && font.value.advance[0] == 10.0f && font.value.advance[kMeshAdvances - 1] == 10.0f + static_cast<float>(kMeshAdvances - 1));
  if (font.ok()) CHECK(font.value.glyphs[2][0].vertices.size() == 3 && font.value.glyphs[2][0].vertices[1].x == 33 && font.value.glyphs[2][0].vertices[1].y == -15);
  CHECK(!readHudMeshFont(makeGlyphPack(kMeshGlyphs - 1, 64), image, release).ok());   // the wrong number of glyphs
  CHECK(!readHudMeshFont(makeGlyphPack(kMeshGlyphs, 63), image, release).ok());       // a vertex of another colour index
  CHECK(!readHudMeshFont(std::vector<std::uint8_t>(4, 0), image, release).ok());      // not a pack

  const auto message = readHudMessage(image, release);
  CHECK(message.ok() && message.value.text == "AB  C" && message.value.timeUp == " UP" && message.value.scales[0] == 1.0f && message.value.scales[2] == 3.0f && message.value.scales[5] == 6.0f);
  CHECK(font.ok() && font.value.terminatorAdvance == 7.5f);   // the word the width routine reads for a string's end
  const auto read = readHudCountdown(image, release);
  if (read.ok()) {   // the countdown: its string and its eleven floats in order
    const HudCountdown& countdown = read.value;
    CHECK(countdown.goText == "  GO" && countdown.ringDegree == 100.0f && countdown.ringStep == 101.0f && countdown.ringHalfTurn == 102.0f && countdown.ringSqueeze == 103.0f && countdown.ringLength == 104.0f);
    CHECK(countdown.digitScale == 105.0f && countdown.digitDegree == 106.0f && countdown.digitQuarter == 107.0f && countdown.goX == 108.0f && countdown.goGrowth == 109.0f && countdown.goDegree == 110.0f);
  }
  CHECK(read.ok());
  HudRelease noGo = release;
  noGo.goText = kGo + 0x20;   // zeroes: an empty string
  CHECK(!readHudCountdown(image, noGo).ok());
  HudRelease noTimeUp = release;
  noTimeUp.timeUpText = kTimeUp + 0x40;   // zeroes: an empty string
  CHECK(!readHudMessage(image, noTimeUp).ok());                                     // no TIME UP string
  CHECK(!readHudMessage(imageWith("", 200), release).ok());                         // empty
  CHECK(!readHudMessage(imageWith(std::string("AB"), 200), release).ok());      // a character the font has no advance for
  CHECK(!readHudMessage(imageWith(std::string(70, 'A'), 200), release).ok());       // no end within the longest text

  const auto fade = readHudFadeTable(image, release);
  CHECK(fade.ok() && fade.value[0] == 0 && fade.value[1] == 10 && fade.value[kFadeSteps - 1] == kFadeFull);
  CHECK(!readHudFadeTable(imageWith("A", 199), release).ok());   // the last word is not the full step
}

int main() {
  testMeshText();
  testNeedleFile();
  testNeedleHub();
  testMapMarkerRows();
  testFont();
  testFiles();
  testKindOfCar();
  testSweep();
  testSprites();
  testTexture();
  testPack();
  testCommonSheet();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
