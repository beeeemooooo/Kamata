// The cars' reflection pictures (src/assets/texture/reflection_sources.h) without a disc: the entry the loader reads for a course key is the first entry plus a signed byte of the executable's
// table, and a file that is not a bundle of one chain is refused. The disc's own files are checked by `kamatatool reflection-art` (tests/disc_tests.cmake).
#include <cstdint>
#include <cstdio>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "assets/texture/gs_image_memory.h"
#include "assets/texture/reflection_sources.h"
#include "assets/texture/register_texture.h"
#include "check.h"
#include "load_test_support.h"

int g_failures = 0;

namespace {

namespace assets = kamata::assets;

assets::ExecutableImage executable() {
  const assets::ReflectionRelease& release = assets::knownReleases()[0].reflection;
  std::vector<std::uint8_t> bytes(release.courseKeys, 0);
  bytes[0] = 1;
  bytes[1] = 3;
  bytes[2] = 5;
  bytes[3] = 0xFF;  // -1: before the first entry
  auto image = assets::ExecutableImage::parse(kamata::load_test::makeElf({{release.entryTable, bytes}}));
  CHECK(image.ok());
  return std::move(image.value);
}

void testEntry() {
  const auto image = executable();
  const assets::ReleaseInfo& release = assets::knownReleases()[0];
  CHECK(release.reflection.firstEntry == 261);
  const auto entry = assets::reflectionEntryOf(release, image, 2);
  CHECK(entry.ok() && entry.value == 266);
  CHECK(assets::reflectionEntryOf(release, image, 4).ok() && assets::reflectionEntryOf(release, image, 4).value == 261);
  CHECK(!assets::reflectionEntryOf(release, image, 3).ok());                                // a negative byte
  CHECK(!assets::reflectionEntryOf(release, image, release.reflection.courseKeys).ok());   // a key past the table
}

void testRefusals() {
  const assets::ReflectionRelease& release = assets::knownReleases()[0].reflection;
  CHECK(!assets::readReflectionSources({}, release).ok());                                   // no bundle header
  const std::vector<std::uint8_t> twoChains = {2, 0, 0, 0, 12, 0, 0, 0, 12, 0, 0, 0};
  CHECK(!assets::readReflectionSources(twoChains, release).ok());                            // two chains, not one
  const std::vector<std::uint8_t> outside = {1, 0, 0, 0, 0xFF, 0, 0, 0};
  CHECK(!assets::readReflectionSources(outside, release).ok());                              // a chain that starts outside the entry
}

// Mode 3's strip picture (D1133): the register is entry 3 of the word table at 0x2F5230, T4HL at the block mode 2's T4HH picture has, so it is the low nibble of the words mode 2 reads the high nibble of.
void testThirdPicture() {
  const assets::ReflectionRelease& release = assets::knownReleases()[0].reflection;
  const assets::RegisterFields two = assets::parseTextureRegister(release.stripTex0[2]);
  const assets::RegisterFields three = assets::parseTextureRegister(release.stripTex0[3]);
  CHECK(three.formatCode == static_cast<std::uint32_t>(assets::gs::PixelFormat::T4HL) && two.formatCode == static_cast<std::uint32_t>(assets::gs::PixelFormat::T4HH));
  CHECK(three.texelBlock == 0x1080 && three.texelBlock == two.texelBlock && three.widthIn64 == 4 && three.widthLog2 == 8 && three.heightLog2 == 7);
  CHECK(three.paletteBlock == 0x2399 && two.paletteBlock == 0x239A);
  assets::gs::ImageMemory memory;
  const assets::gs::PixelBuffer high{two.texelBlock, two.widthIn64, assets::gs::PixelFormat::T4HH};
  const assets::gs::PixelBuffer low{three.texelBlock, three.widthIn64, assets::gs::PixelFormat::T4HL};
  memory.write(high, 5, 3, 0xA);
  memory.write(low, 5, 3, 0x6);
  const auto a = assets::readRegisterTexture(memory, two, std::nullopt);
  const auto b = assets::readRegisterTexture(memory, three, std::nullopt);
  CHECK(a.ok() && b.ok() && a.value.width == 256 && b.value.width == 256 && a.value.height == 128 && b.value.height == 128);
  CHECK(a.value.indices[3 * 256 + 5] == 0xA && b.value.indices[3 * 256 + 5] == 0x6);   // the two pictures are different texels of the same words
}

}  // namespace

int main() {
  testEntry();
  testRefusals();
  testThirdPicture();
  if (g_failures == 0) std::printf("reflection sources tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
