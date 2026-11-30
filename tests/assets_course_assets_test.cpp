// The course side of the assets layer over made-up data (docs/formats/COURSE_MODEL.md, 7 to 10): the DMA chain of a course's textures,
// the textures read out of the memory it composes (with mip levels), the visibility lists, the props file, the redraw texture read from
// instructions, and the texels some draws sample. No byte of the game is in it; the match against the game's own files is the disc
// test (`course-assets-survey`).
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/geometry/course_geometry.h"
#include "assets/geometry/course_props.h"
#include "assets/geometry/course_redraw_texture.h"
#include "assets/geometry/course_texture_coverage.h"
#include "assets/geometry/course_texture_requests.h"
#include "assets/geometry/course_visibility.h"
#include "assets/geometry/file_view.h"
#include "assets/release.h"
#include "assets/texture/course_chain.h"
#include "assets/texture/course_texture_reader.h"
#include "assets/texture/course_texture_variant_maker.h"
#include "assets/texture/course_textures.h"
#include "assets/texture/texture_rect.h"
#include "assets_test_support.h"
#include "check.h"

using namespace kamata;
using namespace kamata::assets;
using namespace kamata::assets::geometry;

int g_failures = 0;

namespace {

// ---- A texture chain, made here ------------------------------------------------------------------------------------------------

void put32(std::vector<std::uint8_t>& out, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
void put64(std::vector<std::uint8_t>& out, std::uint64_t v) {
  put32(out, static_cast<std::uint32_t>(v));
  put32(out, static_cast<std::uint32_t>(v >> 32));
}

// A stream of GIF packets that uploads rectangles into the image memory.
struct GifBuilder {
  std::vector<std::uint8_t> bytes;

  void registers(const std::vector<std::pair<std::uint64_t, unsigned>>& writes) {  // address-and-data packet
    put64(bytes, writes.size() | std::uint64_t{1} << 60);
    put64(bytes, 0xE);
    for (const auto& [value, address] : writes) {
      put64(bytes, value);
      put64(bytes, address);
    }
  }

  // Uploads the rectangle `w` x `h` at (x, y) of the buffer at block `dbp` (width `dbw` in 64-texel units, mode `psm`) from `image`
  // (a whole number of quadwords).
  void upload(std::uint32_t dbp, std::uint32_t dbw, std::uint32_t psm, std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h, const std::vector<std::uint8_t>& image) {
    registers({{std::uint64_t{dbp} << 32 | std::uint64_t{dbw} << 48 | std::uint64_t{psm} << 56, 0x50},
               {std::uint64_t{x} << 32 | std::uint64_t{y} << 48, 0x51},
               {std::uint64_t{w} | std::uint64_t{h} << 32, 0x52},
               {0, 0x53}});
    put64(bytes, image.size() / 16 | std::uint64_t{2} << 58);
    put64(bytes, 0);
    bytes.insert(bytes.end(), image.begin(), image.end());
  }
};

// The DMA chain a course's file holds: one "cnt" block that carries `gif` straight to the GIF, and the closing "ret".
std::vector<std::uint8_t> dmaChain(const std::vector<std::uint8_t>& gif) {
  std::vector<std::uint8_t> chain;
  const std::uint32_t quadwords = static_cast<std::uint32_t>(gif.size() / 16);
  put32(chain, quadwords | 1u << 28);
  put32(chain, 0);
  put32(chain, 0);
  put32(chain, 0x51000000u | quadwords);
  chain.insert(chain.end(), gif.begin(), gif.end());
  put32(chain, 6u << 28);
  put32(chain, 0);
  put32(chain, 0);
  put32(chain, 0);
  return chain;
}

// 32-bit texel words in order, 16 of them: a palette of 16 entries.
std::vector<std::uint8_t> paletteImage(std::uint32_t seed) {
  std::vector<std::uint8_t> out;
  for (std::uint32_t n = 0; n < 16; ++n) put32(out, seed + n * 0x01010101u);
  return out;
}

// The 4-bit image of a w x h rectangle whose texel (x, y) is `value(x, y)`: two texels a byte, the first in the low half, rows one after
// the other (w even), padded to a quadword.
template <class F>
std::vector<std::uint8_t> texelImage(std::uint32_t w, std::uint32_t h, F value) {
  std::vector<std::uint8_t> out;
  for (std::uint32_t y = 0; y < h; ++y) {
    for (std::uint32_t x = 0; x < w; x += 2) out.push_back(static_cast<std::uint8_t>(value(x, y) | value(x + 1, y) << 4));
  }
  while (out.size() % 16 != 0) out.push_back(0);
  return out;
}

constexpr std::uint32_t kTexelBase = 0x2000, kPaletteBase = 0x3800;

std::uint32_t levelZero(std::uint32_t x, std::uint32_t y) { return (x + 2 * y) & 15; }
std::uint32_t levelOne(std::uint32_t x, std::uint32_t y) { return (3 * x + y) & 15; }

TextureKey testKey() {
  TextureKey key;
  key.base = kTexelBase;
  key.bufferWidth = 2;
  key.format = TexelFormat::Indexed4;
  key.widthLog2 = 5;
  key.heightLog2 = 4;
  key.paletteBase = kPaletteBase;
  key.paletteFormat = PaletteFormat::Rgba32;
  return key;
}

// A chain with one texture of 32 x 16 with a second level of 16 x 8 right after it, and its palette.
std::vector<std::uint8_t> testChain() {
  GifBuilder gif;
  gif.upload(kPaletteBase, 1, 0, 0, 0, 8, 2, paletteImage(0x00000010));
  gif.upload(kTexelBase, 2, 20, 0, 0, 32, 16, texelImage(32, 16, levelZero));
  gif.upload(kTexelBase + 1, 2, 20, 0, 0, 16, 8, texelImage(16, 8, levelOne));
  return dmaChain(gif.bytes);
}

void testChainUnwrap() {
  const std::vector<std::uint8_t> chain = testChain();
  const auto stream = extractChainGifStream(chain);
  CHECK(stream.ok());
  CHECK(stream.value.size() + 32 == chain.size());  // the block's tag and the closing tag

  CHECK(!extractChainGifStream({}).ok());  // no closing tag
  auto cut = chain;
  cut.resize(cut.size() - 16);
  CHECK(!extractChainGifStream(cut).ok());  // the closing tag is gone
  auto extra = chain;
  extra.resize(extra.size() + 16);
  CHECK(!extractChainGifStream(extra).ok());  // bytes after the closing tag
  auto wrongCount = chain;
  wrongCount[12] ^= 1;  // the direct code's count is not the block's
  CHECK(!extractChainGifStream(wrongCount).ok());
  auto address = chain;
  address[4] = 1;  // a tag with an address
  CHECK(!extractChainGifStream(address).ok());
  auto otherCode = chain;
  otherCode[15] = 0x50;  // direct, not direct-high
  CHECK(!extractChainGifStream(otherCode).ok());
}

void testTexturesAndLevels() {
  const std::vector<std::uint8_t> chain = testChain();
  const std::span<const std::uint8_t> chains[] = {chain};
  auto memory = composeCourseMemory(chains);
  CHECK(memory.ok());
  const std::vector<TextureRequest> requests = {{testKey(), 1}};
  auto textures = readCourseTextures(memory.value, requests, 2);
  CHECK(textures.ok());
  const CourseTexture* texture = textures.value.find(testKey());
  CHECK(texture != nullptr);
  if (!texture) return;
  CHECK(texture->levels.size() == 2);
  const CpuTexture& zero = texture->levels[0];
  const CpuTexture& one = texture->levels[1];
  CHECK(zero.width == 32 && zero.height == 16 && one.width == 16 && one.height == 8);
  bool zeroOk = true, oneOk = true;
  for (std::uint32_t y = 0; y < 16; ++y)
    for (std::uint32_t x = 0; x < 32; ++x) zeroOk = zeroOk && zero.indices[y * 32 + x] == levelZero(x, y);
  for (std::uint32_t y = 0; y < 8; ++y)
    for (std::uint32_t x = 0; x < 16; ++x) oneOk = oneOk && one.indices[y * 16 + x] == levelOne(x, y);
  CHECK(zeroOk);
  CHECK(oneOk);
  for (std::uint32_t n = 0; n < 16; ++n) CHECK(zero.palette[n] == 0x10u + n * 0x01010101u);
  CHECK(zero.indexed && zero.palette[16] == 0);

  // On a memory filled with 0xFF the same texels and palette read back: nothing the chain wrote depends on the fill.
  auto filled = composeCourseMemory(chains, 0xFF);
  auto again = readCourseTextures(filled.value, requests, 1);
  CHECK(again.ok() && again.value.textures()[0].levels[0].indices == zero.indices && again.value.textures()[0].levels[1].indices == one.indices);

  // A key that was not asked for is not found; the same key twice is read once, with the most levels either asks for.
  TextureKey other = testKey();
  other.base = 0x2400;
  CHECK(textures.value.find(other) == nullptr);
  const std::vector<TextureRequest> twice = {{testKey(), 0}, {testKey(), 1}};
  auto merged = readCourseTextures(memory.value, twice, 3);
  CHECK(merged.ok() && merged.value.size() == 1 && merged.value.textures()[0].levels.size() == 2);
}

void testTextureRefusals() {
  const std::vector<std::uint8_t> chain = testChain();
  const std::span<const std::uint8_t> chains[] = {chain};
  auto memory = composeCourseMemory(chains);
  const auto refuses = [&](TextureKey key, unsigned levels) {
    const std::vector<TextureRequest> requests = {{key, static_cast<std::uint8_t>(levels)}};
    return !readCourseTextures(memory.value, requests, 1).ok();
  };
  TextureKey key = testKey();
  key.format = TexelFormat::Indexed8;   // the menus' engines are 8-bit (K8 R1 part 4): one level and the palette at offset 0 only
  CHECK(refuses(key, 1));
  key.paletteOffset = 1;
  CHECK(refuses(key, 0));
  key = testKey();
  key.format = TexelFormat::Indexed8High;
  CHECK(refuses(key, 0));
  key = testKey();
  key.paletteFormat = PaletteFormat::Rgba16;
  CHECK(refuses(key, 0));
  key = testKey();
  key.paletteLinear = true;
  CHECK(refuses(key, 0));
  key = testKey();
  key.bufferWidth = 3;  // odd: a page of 4-bit texels is 128 wide
  CHECK(refuses(key, 0));
  key = testKey();
  key.base = 0x3FF8;  // past the end of memory
  key.widthLog2 = 10;
  key.heightLog2 = 10;
  key.bufferWidth = 16;
  CHECK(refuses(key, 0));
  CHECK(refuses(testKey(), 11));

  // A chain that is not plain transfers: a register nobody has seen written.
  GifBuilder gif;
  gif.registers({{0, 0x46}});
  const std::vector<std::uint8_t> odd = dmaChain(gif.bytes);
  const std::span<const std::uint8_t> oddChains[] = {odd};
  CHECK(!composeCourseMemory(oddChains).ok());
}

// The menus' engines' eight-bit pictures (K8 R1 part 4): a 16 x 16 picture of 8-bit texels (PSMT8, two 64-texel pages wide as the engines' are) and its 256-entry palette (CSM1, uploaded as a 16 x 16 rectangle of 32-bit
// texels, whose entry n sits at the texel x = (n & 7) | (n >> 4 & 1) << 3, y = (n >> 5) << 1 | (n >> 3 & 1)) read back with their indices and every palette entry, the same on a memory filled with 0xFF.
void testEightBitTexture() {
  constexpr std::uint32_t kBase = 0x2400, kPalette = 0x3A00;
  const auto texel = [](std::uint32_t x, std::uint32_t y) { return (x * 7 + y * 13) & 0xFF; };
  const auto colour = [](std::uint32_t x, std::uint32_t y) { return 0x80000000u | (y * 16 + x) * 0x00010203u; };
  std::vector<std::uint8_t> indices, palette;
  for (std::uint32_t y = 0; y < 16; ++y)
    for (std::uint32_t x = 0; x < 16; ++x) indices.push_back(static_cast<std::uint8_t>(texel(x, y)));
  for (std::uint32_t y = 0; y < 16; ++y)
    for (std::uint32_t x = 0; x < 16; ++x) put32(palette, colour(x, y));
  GifBuilder gif;
  gif.upload(kPalette, 1, 0, 0, 0, 16, 16, palette);
  gif.upload(kBase, 2, 19, 0, 0, 16, 16, indices);
  const std::vector<std::uint8_t> chain = dmaChain(gif.bytes);
  const std::span<const std::uint8_t> chains[] = {chain};
  TextureKey key;
  key.base = kBase;
  key.bufferWidth = 2;
  key.format = TexelFormat::Indexed8;
  key.widthLog2 = 4;
  key.heightLog2 = 4;
  key.paletteBase = kPalette;
  key.paletteFormat = PaletteFormat::Rgba32;
  const std::vector<TextureRequest> requests = {{key, 0}};
  for (const std::uint8_t fill : {std::uint8_t{0}, std::uint8_t{0xFF}}) {
    const auto memory = composeCourseMemory(chains, fill);
    CHECK(memory.ok());
    if (!memory.ok()) return;
    const auto textures = readCourseTextures(memory.value, requests, 1);
    CHECK(textures.ok());
    if (!textures.ok()) return;
    const CourseTexture* found = textures.value.find(key);
    CHECK(found != nullptr && found->levels.size() == 1);
    if (found == nullptr || found->levels.size() != 1) return;
    const CpuTexture& picture = found->levels[0];
    CHECK(picture.width == 16 && picture.height == 16 && picture.indexed && picture.indices.size() == 256 && picture.palette.size() == 256);
    bool indicesOk = picture.indices.size() == 256, paletteOk = picture.palette.size() == 256;
    for (std::uint32_t y = 0; indicesOk && y < 16; ++y)
      for (std::uint32_t x = 0; x < 16; ++x) indicesOk = indicesOk && picture.indices[y * 16 + x] == texel(x, y);
    for (std::uint32_t n = 0; paletteOk && n < 256; ++n) paletteOk = picture.palette[n] == colour((n & 7) | (n >> 4 & 1) << 3, (n >> 5) << 1 | (n >> 3 & 1));
    CHECK(indicesOk);
    CHECK(paletteOk);
  }
}

// ---- The visibility lists ------------------------------------------------------------------------------------------------------

// A model header at 0x20 with `sections` x 8 lists, one list per entry of `counts` (the same for every section here) and `blockCount`
// blocks (their records, 0x40 each, follow the lists).
std::vector<std::uint8_t> visibilityFile(std::uint32_t sections, std::uint32_t blockCount, const std::vector<std::vector<std::uint16_t>>& lists, std::int16_t shift = -220) {
  const std::size_t modelAt = 0x20;
  const std::size_t table = 12 + std::size_t{sections} * 8 * 4;
  std::vector<std::uint8_t> out(modelAt, 0);
  put32(out, sections | static_cast<std::uint32_t>(static_cast<std::uint16_t>(shift)) << 16);
  put32(out, blockCount);
  std::size_t at = table;  // from the model header
  std::vector<std::size_t> starts;
  for (std::uint32_t i = 0; i < sections * 8; ++i) {
    starts.push_back(at);
    at += (8 + lists[i % lists.size()].size() * 2 + 3) / 4 * 4;
  }
  put32(out, static_cast<std::uint32_t>(at));  // the block records follow the lists
  for (const std::size_t s : starts) put32(out, static_cast<std::uint32_t>(s));
  for (std::uint32_t i = 0; i < sections * 8; ++i) {
    const auto& list = lists[i % lists.size()];
    put32(out, static_cast<std::uint32_t>(list.size()));
    out.push_back(static_cast<std::uint8_t>(list.size() / 2));  // header counts: halves of the list (never above its length)
    out.push_back(static_cast<std::uint8_t>(std::min<std::size_t>(list.size(), list.size() / 2 + 1)));
    out.push_back(static_cast<std::uint8_t>(list.size()));
    out.push_back(static_cast<std::uint8_t>(list.size() / 3));
    for (const std::uint16_t block : list) {
      out.push_back(static_cast<std::uint8_t>(block));
      out.push_back(static_cast<std::uint8_t>(block >> 8));
    }
    while ((out.size() - modelAt) % 4 != 0) out.push_back(0);
  }
  out.resize(out.size() + std::size_t{blockCount} * 0x40, 0);
  return out;
}

void testVisibility() {
  const std::vector<std::vector<std::uint16_t>> lists = {{3, 1, 2}, {5, 4}, {}, {0, 6, 7, 1, 2}};
  const auto file = visibilityFile(2, 8, lists);
  auto visibility = liftVisibility(FileView::stored(file), 0x20, 8);
  CHECK(visibility.ok());
  if (!visibility.ok()) {
    std::printf("visibility: %s\n", visibility.error.c_str());
    return;
  }
  CHECK(visibility.value.sections() == 2);
  CHECK(visibility.value.nodeShift == -220);
  const VisibilityList& first = visibility.value.list(0, 0);
  CHECK(first.count == 3 && first.blocks == std::vector<std::uint16_t>({3, 1, 2}));
  CHECK(first.countView1 == 1 && first.countView23 == 2 && first.nearOther == 3 && first.nearView1 == 1);
  CHECK(visibility.value.list(1, 1).blocks == std::vector<std::uint16_t>({5, 4}));
  CHECK(visibility.value.list(1, 2).count == 0);
  CHECK(visibility.value.list(1, 7).blocks.size() == 5);
  CHECK(hashVisibility(visibility.value) == hashVisibility(liftVisibility(FileView::stored(file), 0x20, 8).value));

  // The file the loader left: every pointer is an address (here the file is mapped at 0x100000).
  auto relocated = file;
  const auto add = [&](std::size_t at, std::uint32_t delta) {
    std::uint32_t v = 0;
    for (int i = 3; i >= 0; --i) v = v << 8 | relocated[at + i];
    v += delta;
    for (int i = 0; i < 4; ++i) relocated[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
  };
  add(0x20 + 8, 0x100000 + 0x20);  // the record pointer is relative to the model header; the loader adds the model's address
  for (std::size_t i = 0; i < 16; ++i) add(0x20 + 12 + 4 * i, 0x100000 + 0x20);
  auto fromImage = liftVisibility(FileView::relocated(relocated, 0x100000), 0x20, 8);
  CHECK(fromImage.ok() && hashVisibility(fromImage.value) == hashVisibility(visibility.value));

  // Refusals.
  CHECK(!liftVisibility(FileView::stored(file), 0x20, 7).ok());  // the header's block count differs from the one given
  auto badBlock = visibilityFile(2, 8, {{9}});
  CHECK(!liftVisibility(FileView::stored(badBlock), 0x20, 8).ok());  // a block number past the count
  auto gap = file;
  gap[0x20 + 12 + 4] += 4;  // the second list starts four bytes late: the lists no longer tile
  CHECK(!liftVisibility(FileView::stored(gap), 0x20, 8).ok());
  auto overCount = file;
  const std::size_t firstList = 0x20 + (overCount[0x20 + 12] | overCount[0x20 + 13] << 8);
  overCount[firstList + 6] = 200;  // a "near" count above the list's length
  CHECK(!liftVisibility(FileView::stored(overCount), 0x20, 8).ok());
}

// ---- The props file ------------------------------------------------------------------------------------------------------------

void testProps() {
  GifBuilder gif;
  gif.upload(kPaletteBase, 1, 0, 0, 0, 8, 2, paletteImage(1));
  const std::vector<std::uint8_t> chainA = dmaChain(gif.bytes);
  std::vector<std::uint8_t> file;
  const std::uint32_t chainAt = 16, setAt = static_cast<std::uint32_t>(16 + chainA.size());
  put32(file, 2);
  put32(file, chainAt);
  put32(file, setAt);
  put32(file, 0);
  file.insert(file.end(), chainA.begin(), chainA.end());
  put32(file, 1);   // one part
  put32(file, 12);  // its source, relative to the set
  put32(file, 0x80000000u);
  put32(file, 0);
  put64(file, 0);  // the part: one chunk of size zero ends it
  put64(file, 0);
  auto props = liftCourseProps(FileView::stored(file));
  CHECK(props.ok());
  CHECK(props.value.parts.size() == 1 && props.value.frameChains.size() == 1);
  CHECK(props.value.frameChains[0].offset == chainAt && props.value.frameChains[0].bytes == chainA.size());
  const auto chain = std::span<const std::uint8_t>(file).subspan(props.value.frameChains[0].offset, props.value.frameChains[0].bytes);
  CHECK(extractChainGifStream(chain).ok());

  std::vector<std::uint8_t> onlyParts;  // a table of one entry: the part set alone
  put32(onlyParts, 1);
  put32(onlyParts, 8);
  put32(onlyParts, 1);
  put32(onlyParts, 12);
  put32(onlyParts, 0x80000000u);
  put64(onlyParts, 0);
  put64(onlyParts, 0);
  auto alone = liftCourseProps(FileView::stored(onlyParts));
  CHECK(alone.ok() && alone.value.frameChains.empty() && alone.value.parts.size() == 1);

  auto unordered = file;
  unordered[5] = 0x7F;  // the first pointer is past the second
  CHECK(!liftCourseProps(FileView::stored(unordered)).ok());
  CHECK(!liftCourseProps(FileView::stored(std::vector<std::uint8_t>{0, 0, 0, 0})).ok());  // a table of no entries
}

// ---- The redraw texture --------------------------------------------------------------------------------------------------------

std::vector<std::uint8_t> redrawInstructions(std::uint16_t a, std::uint16_t b, std::uint16_t c, std::uint16_t d) {
  std::vector<std::uint8_t> out;
  put32(out, 0x3C020000u | a);  // lui v0, a
  put32(out, 0x34420000u | b);  // ori v0, v0, b
  put32(out, 0x00021438u);      // dsll v0, v0, 16
  put32(out, 0x34420000u | c);
  put32(out, 0x00021438u);
  put32(out, 0x34420000u | d);
  return out;
}

void testRedrawTexture() {
  ReleaseInfo release{"made", "BOOT", "ARCHIVE", 0, 0};
  release.geometry.redrawTextureCodeOffset = 8;
  release.geometry.cinematicRedrawTextureCodeOffset = 40;   // the cinematic's six follow the race's, after eight bytes of something else
  const auto readAt = [&](std::vector<std::uint8_t> instructions, RedrawSite site) {
    std::vector<std::uint8_t> executable(site == RedrawSite::Race ? 8 : 40, 0xEE);
    executable.insert(executable.end(), instructions.begin(), instructions.end());
    test::MemoryFiles files;
    files.add("BOOT", executable);
    return readRedrawTexture(files, release, site);
  };
  const auto read = [&](std::vector<std::uint8_t> instructions) { return readAt(std::move(instructions), RedrawSite::Race); };
  // The register value 0x2004700621412300: texels at block 0x2300, 4 x 64 wide, 4-bit, 256 x 256, palette at block 0x2380.
  const auto key = read(redrawInstructions(0x2004, 0x7006, 0x2141, 0x2300));
  CHECK(key.ok());
  CHECK(key.value.base == 0x2300 && key.value.bufferWidth == 4 && key.value.format == TexelFormat::Indexed4);
  CHECK(key.value.widthLog2 == 8 && key.value.heightLog2 == 8 && key.value.paletteBase == 0x2380 && key.value.paletteOffset == 0);
  auto notShift = redrawInstructions(0x2004, 0x7006, 0x2141, 0x2300);
  notShift[8] ^= 1;  // the first shift is another instruction
  CHECK(!read(notShift).ok());
  auto notLoad = redrawInstructions(0x2004, 0x7006, 0x2141, 0x2300);
  notLoad[3] = 0x24;  // an addiu where the lui should be
  CHECK(!read(notLoad).ok());
  test::MemoryFiles empty;
  empty.add("BOOT", std::vector<std::uint8_t>(10, 0));
  CHECK(!readRedrawTexture(empty, release, RedrawSite::Race).ok());  // the file ends inside the instructions
  // The same six on another register (the opening cinematic's function builds its value in a2: lui 0x3C06, ori 0x34C6, dsll 0x00063438) read alike: 0x2004740621413DC0 is the picture at block 0x3DC0
  // with its palette at block 0x23A0. A sequence that changes register half way is not the six.
  const auto onRegisterSix = [](std::vector<std::uint8_t> instructions) {
    const std::uint32_t words[6] = {0x3C060000u, 0x34C60000u, 0x00063438u, 0x34C60000u, 0x00063438u, 0x34C60000u};
    for (std::size_t i = 0; i < 6; ++i) {
      const std::uint32_t immediate = i == 2 || i == 4 ? 0u : std::uint32_t{instructions[4 * i]} | std::uint32_t{instructions[4 * i + 1]} << 8;
      const std::uint32_t word = words[i] | immediate;
      for (std::size_t b = 0; b < 4; ++b) instructions[4 * i + b] = static_cast<std::uint8_t>(word >> (8 * b));
    }
    return instructions;
  };
  const auto cinematic = readAt(onRegisterSix(redrawInstructions(0x2004, 0x7406, 0x2141, 0x3DC0)), RedrawSite::Cinematic);   // read at the cinematic's offset: the race's holds filler here
  CHECK(cinematic.ok());
  CHECK(cinematic.value.base == 0x3DC0 && cinematic.value.paletteBase == 0x23A0 && cinematic.value.widthLog2 == 8 && cinematic.value.heightLog2 == 8);
  auto mixed = onRegisterSix(redrawInstructions(0x2004, 0x7406, 0x2141, 0x3DC0));
  const auto plain = redrawInstructions(0x2004, 0x7406, 0x2141, 0x3DC0);
  for (std::size_t b = 4; b < 8; ++b) mixed[b] = plain[b];   // the or is on v0, the others on a2
  CHECK(!read(mixed).ok());
  // The zero register builds nothing: the six on it are refused.
  auto onZero = redrawInstructions(0x2004, 0x7406, 0x2141, 0x3DC0);
  const std::uint32_t zeroWords[6] = {0x3C000000u, 0x34000000u, 0x00000438u, 0x34000000u, 0x00000438u, 0x34000000u};
  for (std::size_t i = 0; i < 6; ++i) {
    const std::uint32_t word = zeroWords[i] | (i == 2 || i == 4 ? 0u : std::uint32_t{onZero[4 * i]} | std::uint32_t{onZero[4 * i + 1]} << 8);
    for (std::size_t b = 0; b < 4; ++b) onZero[4 * i + b] = static_cast<std::uint8_t>(word >> (8 * b));
  }
  CHECK(!read(onZero).ok());
}

// ---- The texels the draws sample -----------------------------------------------------------------------------------------------

Material texturedMaterial(const TextureKey& key, WrapMode u, WrapMode v) {
  Material m;
  m.primitive.textured = true;
  m.texture = key;
  m.wrap.u = u;
  m.wrap.v = v;
  return m;
}

// One block, one pass, one triangle with the given texture coordinates.
CourseGeometry oneTriangle(const Material& material, const std::array<std::array<float, 2>, 3>& uv) {
  PassGeometry pass;
  for (const auto& c : uv) pass.mesh.vertices.push_back({{0, 0, 0}, {1, 1, 1, 1}, {c[0], c[1]}});
  pass.mesh.indices = {0, 1, 2};
  pass.mesh.ranges.push_back({0, 3, material});
  CourseGeometry course;
  course.blocks.resize(1);
  course.blocks[0].passes[0] = std::move(pass);
  return course;
}

std::size_t sampledCount(const TextureUse& use) {
  std::size_t n = 0;
  for (std::uint32_t y = 0; y < use.height; ++y)
    for (std::uint32_t x = 0; x < use.width; ++x) n += use.samples(x, y) ? 1 : 0;
  return n;
}

void testTextureUses() {
  const TextureKey key = testKey();  // 32 x 16
  {
    // The corner triangle (0,0) (0.5,0) (0,0.5) samples the box [0, 0.5] x [0, 0.5]: columns 0..15, rows 0..7.
    const auto uses = courseTextureCoverage(oneTriangle(texturedMaterial(key, WrapMode::Clamp, WrapMode::Clamp), {{{0, 0}, {0.5f, 0}, {0, 0.5f}}}));
    CHECK(uses.ok() && uses.value.size() == 1);
    const TextureUse& use = uses.value[0];
    CHECK(sampledCount(use) == 16 * 8 && use.samples(0, 0) && use.samples(15, 7) && !use.samples(16, 0) && !use.samples(0, 8));
    CHECK(use.width == 32 && use.height == 16 && use.extraLevels == 0);
  }
  {
    // A triangle up to exactly 1.0 ends on the last texel, not past it.
    const auto uses = courseTextureCoverage(oneTriangle(texturedMaterial(key, WrapMode::Repeat, WrapMode::Repeat), {{{0, 0}, {1, 0}, {0, 1}}}));
    CHECK(uses.ok() && sampledCount(uses.value[0]) == 32 * 16);
  }
  {
    // A repeat past 1.0 comes back in at the other edge: u from 0.75 to 1.25 takes columns 24..31 and 0..7.
    const auto uses = courseTextureCoverage(oneTriangle(texturedMaterial(key, WrapMode::Repeat, WrapMode::Clamp), {{{0.75f, 0}, {1.25f, 0}, {0.75f, 0.0625f}}}));
    const TextureUse& use = uses.value[0];
    CHECK(use.samples(24, 0) && use.samples(31, 0) && use.samples(0, 0) && use.samples(7, 0) && !use.samples(8, 0) && !use.samples(23, 0));
  }
  {
    // A clamp holds a coordinate past 1.0 at the last texel.
    const auto uses = courseTextureCoverage(oneTriangle(texturedMaterial(key, WrapMode::Clamp, WrapMode::Clamp), {{{0.75f, 0}, {1.5f, 0}, {0.75f, 0.0625f}}}));
    const TextureUse& use = uses.value[0];
    CHECK(use.samples(24, 0) && use.samples(31, 0) && !use.samples(0, 0));
  }
  {
    // A region repeat keeps the bits of the coordinate the mask names and sets the others: here (u & 7) | 16 and (v & 3) | 8.
    Material m = texturedMaterial(key, WrapMode::RegionRepeat, WrapMode::RegionRepeat);
    m.wrap.minU = 7;
    m.wrap.maxU = 16;
    m.wrap.minV = 3;
    m.wrap.maxV = 8;
    const auto uses = courseTextureCoverage(oneTriangle(m, {{{0, 0}, {1, 0}, {0, 1}}}));
    const TextureUse& use = uses.value[0];
    CHECK(sampledCount(use) == 8 * 4);
    CHECK(use.samples(16, 8) && use.samples(23, 11) && !use.samples(24, 8) && !use.samples(16, 12) && !use.samples(0, 0));
  }
  {
    // A region clamp holds the coordinate inside the region.
    Material m = texturedMaterial(key, WrapMode::RegionClamp, WrapMode::RegionClamp);
    m.wrap.minU = 4;
    m.wrap.maxU = 9;
    m.wrap.minV = 2;
    m.wrap.maxV = 5;
    const auto uses = courseTextureCoverage(oneTriangle(m, {{{0, 0}, {1, 0}, {0, 1}}}));
    CHECK(sampledCount(uses.value[0]) == 6 * 4);
  }
  {
    // Mip levels: the largest number any draw asks for; and a draw that gives its own level addresses is refused.
    Material m = texturedMaterial(key, WrapMode::Clamp, WrapMode::Clamp);
    m.sampling.maxMipLevel = 2;
    m.sampling.automaticMipBase = true;
    const auto uses = courseTextureCoverage(oneTriangle(m, {{{0, 0}, {1, 0}, {0, 1}}}));
    CHECK(uses.ok() && uses.value[0].extraLevels == 2);
    m.sampling.automaticMipBase = false;
    CHECK(!courseTextureCoverage(oneTriangle(m, {{{0, 0}, {1, 0}, {0, 1}}})).ok());
  }
  {
    // Untextured draws, and a texture register written as zero (no picture), name nothing.
    Material plain;
    CHECK(courseTextureCoverage(oneTriangle(plain, {{{0, 0}, {1, 0}, {0, 1}}})).value.empty());
    CHECK(courseTextureCoverage(oneTriangle(texturedMaterial(TextureKey{}, WrapMode::Repeat, WrapMode::Repeat), {{{0, 0}, {1, 0}, {0, 1}}})).value.empty());
  }
  {
    // Two draws with one key make one use whose texels are the union.
    auto course = oneTriangle(texturedMaterial(key, WrapMode::Clamp, WrapMode::Clamp), {{{0, 0}, {0.25f, 0}, {0, 0.25f}}});
    auto second = oneTriangle(texturedMaterial(key, WrapMode::Clamp, WrapMode::Clamp), {{{0.75f, 0.75f}, {1, 0.75f}, {0.75f, 1}}});
    course.blocks.push_back(std::move(second.blocks[0]));
    const auto uses = courseTextureCoverage(course);
    CHECK(uses.ok() && uses.value.size() == 1);
    CHECK(uses.value[0].samples(0, 0) && uses.value[0].samples(31, 15) && !uses.value[0].samples(16, 8));
    const auto requests = courseTextureRequests(course);
    CHECK(requests.ok() && requests.value.requests.size() == 1 && requests.value.requests[0].key == key && requests.value.requests[0].extraLevels == 0);
  }
}

void testRequestsAndLift() {
  const TextureKey key = testKey();
  Material mip = texturedMaterial(key, WrapMode::Clamp, WrapMode::Clamp);
  mip.sampling.maxMipLevel = 1;
  mip.sampling.automaticMipBase = true;
  auto course = oneTriangle(mip, {{{0, 0}, {1, 0}, {0, 1}}});
  Material zero = texturedMaterial(TextureKey{}, WrapMode::Repeat, WrapMode::Repeat);  // no picture
  course.blocks.push_back(oneTriangle(zero, {{{0, 0}, {1, 0}, {0, 1}}}).blocks[0]);
  const auto requests = courseTextureRequests(course);
  CHECK(requests.ok() && requests.value.requests.size() == 1 && requests.value.requests[0].extraLevels == 1 && requests.value.drawsWithoutPicture == 1);

  mip.sampling.automaticMipBase = false;
  const auto refused = courseTextureRequests(oneTriangle(mip, {{{0, 0}, {1, 0}, {0, 1}}}));
  CHECK(!refused.ok() && refused.error.find("block 0 pass 0 range 0") != std::string::npos);  // the draw is named

  // The levels follow each other: 32 x 16 is 512 texels, one block; the 16 x 8 after it starts in the next block.
  const auto levels = courseTextureLevels(key, 2);
  CHECK(levels.size() == 3 && levels[0].base == kTexelBase && levels[1].base == kTexelBase + 1 && levels[2].base == kTexelBase + 2);
  CHECK(levels[0].bufferWidth == 2 && levels[1].bufferWidth == 2 && levels[1].width == 16 && levels[2].height == 4);

  // One call plays the chain and reads the requests; an unplayable chain or an unreadable key names what failed.
  const std::vector<std::uint8_t> chain = testChain();
  const std::span<const std::uint8_t> chains[] = {chain};
  const auto lifted = liftCourseTextures(chains, requests.value.requests, 2);
  CHECK(lifted.ok() && lifted.value.find(key) != nullptr && lifted.value.find(key)->levels.size() == 2);
  TextureKey bad = key;
  bad.format = TexelFormat::Rgba32;
  const std::vector<TextureRequest> badRequests = {{bad, 0}};
  const auto failed = liftCourseTextures(chains, badRequests, 1);
  CHECK(!failed.ok() && failed.error.find("block 0x2000") != std::string::npos);
  const std::vector<std::uint8_t> noChain;
  const std::span<const std::uint8_t> broken[] = {noChain};
  CHECK(!liftCourseTextures(broken, requests.value.requests, 1).ok());
}

}  // namespace

// ---- The animated props' textures (D65): what each of the 24 chains changes, kept sparse, and the rectangle a variant is read in -------------------------------------

bool sameRender(const RenderTexture& a, const RenderTexture& b) { return a.width == b.width && a.height == b.height && a.levels == b.levels; }

// The props file's chains: the small group's nine (chain 0 the default) each upload a 32 x 2 strip at y 4, the big group's fifteen a 32 x 4 strip at y 8; the big group's chain 3 also loads another palette.
std::vector<std::vector<std::uint8_t>> animatedChains() {
  std::vector<std::vector<std::uint8_t>> chains;
  for (std::uint32_t c = 0; c < kPropChains; ++c) {
    GifBuilder gif;
    if (c < kPropSmallChains) {
      gif.upload(kTexelBase, 2, 20, 0, 4, 32, 2, texelImage(32, 2, [c](std::uint32_t x, std::uint32_t) { return (x + c) & 15; }));
    } else {
      const std::uint32_t b = c - static_cast<std::uint32_t>(kPropSmallChains);
      gif.upload(kTexelBase, 2, 20, 0, 8, 32, 4, texelImage(32, 4, [b](std::uint32_t x, std::uint32_t y) { return (x * (b + 1) + y) & 15; }));
      if (b == 3) gif.upload(kPaletteBase, 1, 0, 0, 0, 8, 2, paletteImage(0x00000077));
    }
    chains.push_back(dmaChain(gif.bytes));
  }
  return chains;
}

void testAnimatedVariants() {
  const std::vector<std::uint8_t> course = testChain();
  const std::vector<std::vector<std::uint8_t>> props = animatedChains();
  std::vector<std::span<const std::uint8_t>> propSpans;
  for (const auto& chain : props) propSpans.push_back(chain);
  const std::span<const std::uint8_t> courseOnly[] = {course};
  auto base = composeCourseMemory(courseOnly);
  CHECK(base.ok());
  const std::vector<TextureRequest> requests = {{testKey(), 1}};
  auto variants = makeCourseTextureVariants(base.value, propSpans, requests, 2);
  CHECK(variants.ok());
  const TextureKey key = testKey();

  CHECK(variants.value.changes(key, 0) && variants.value.changes(key, 1));
  CHECK(variants.value.patchOf(key, 0, 1) != nullptr && variants.value.patchOf(key, 1, 14) != nullptr);
  CHECK(variants.value.patchOf(key, 0, 0) == nullptr && variants.value.patchOf(key, 0, 9) == nullptr);   // no chain 0, no chain past the group
  CHECK(variants.value.paletteOf(key, 1, 3) != nullptr && variants.value.paletteOf(key, 1, 4) == nullptr && variants.value.paletteOf(key, 0, 3) == nullptr);
  CHECK(variants.value.bytes() > 0 && variants.value.runCount() >= 22);

  // Every chain's texture, read the long way (the chains played over the course's memory, the whole texture read and expanded), equals the base with the sparse change put over it, whole and cut.
  auto texture = readCourseTexture(base.value, key, 1);
  CHECK(texture.ok());
  struct Rect { std::uint32_t x, y, w, h; };
  for (std::uint32_t group = 0; group < 2; ++group) {
    for (std::uint32_t chain = 1; chain < kPropGroupChains[group]; ++chain) {
      const std::size_t first = group == 0 ? 0 : kPropSmallChains;
      const std::span<const std::uint8_t> played[] = {course, propSpans[first], propSpans[first + chain]};
      auto memory = composeCourseMemory(played);
      CHECK(memory.ok());
      auto changed = readCourseTexture(memory.value, key, 1);
      CHECK(changed.ok());
      for (const Rect rect : {Rect{0, 0, 32, 16}, Rect{0, 0, 16, 8}, Rect{16, 4, 16, 8}, Rect{0, 8, 16, 4}}) {
        auto expected = expandTextureRect(changed.value, rect.x, rect.y, rect.w, rect.h);
        auto got = expandVariantRect(texture.value, variants.value.patchOf(key, group, chain), variants.value.paletteOf(key, group, chain), rect.x, rect.y, rect.w, rect.h);
        CHECK(expected.ok() && got.ok() && sameRender(expected.value, got.value));
      }
    }
  }
  // Without a change the rectangle is the base's own.
  CHECK(sameRender(expandVariantRect(texture.value, nullptr, nullptr, 0, 0, 16, 8).value, expandTextureRect(texture.value, 0, 0, 16, 8).value));
  CHECK(!expandVariantRect(texture.value, variants.value.patchOf(key, 0, 1), nullptr, 1, 0, 16, 8).ok());   // a corner that is not whole texels at the second level

  // A texture whose page the chains do not touch has no variant; a props file with no chains has none; another count of chains is refused.
  TextureKey elsewhere = key;
  elsewhere.base = 0x2400;
  CHECK(!variants.value.changes(elsewhere, 0) && variants.value.patchOf(elsewhere, 0, 1) == nullptr);
  CHECK(makeCourseTextureVariants(base.value, {}, requests, 1).ok() && makeCourseTextureVariants(base.value, {}, requests, 1).value.pages.empty());
  CHECK(!makeCourseTextureVariants(base.value, std::span<const std::span<const std::uint8_t>>(propSpans).first(23), requests, 1).ok());
  // The result does not depend on the thread count.
  auto single = makeCourseTextureVariants(base.value, propSpans, requests, 1);
  CHECK(single.ok() && single.value.bytes() == variants.value.bytes() && single.value.runCount() == variants.value.runCount());
}

int main() {
  testAnimatedVariants();
  testChainUnwrap();
  testTexturesAndLevels();
  testTextureRefusals();
  testEightBitTexture();
  testVisibility();
  testProps();
  testRedrawTexture();
  testTextureUses();
  testRequestsAndLift();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("course assets: all checks passed\n");
  return 0;
}
