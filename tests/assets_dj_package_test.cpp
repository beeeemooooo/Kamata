// The music player's DJ package head (assets/sound/dj_package.h) over made-up bytes: the 70 clips' places and lengths, the blocks as 0x2A3F70 counts them, and the refusals.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "assets/sound/dj_package.h"
#include "check.h"

int g_failures = 0;

namespace {

using kamata::assets::kDjClipCount;
using kamata::assets::kDjPackageHeadBytes;
using kamata::assets::readDjPackageHead;

void put(std::vector<std::uint8_t>& bytes, std::size_t at, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) bytes[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

// A head whose clip `i` starts at 0x120 + i * 0x900 (the disc's head is 0x120 bytes: the places are not on rows, the lengths are whole rows), so each clip is 0x900 bytes: two blocks of 0x800 by the game's count.
std::vector<std::uint8_t> head() {
  std::vector<std::uint8_t> bytes(kDjPackageHeadBytes, 0);
  put(bytes, 0, 0x46);
  for (std::size_t i = 0; i <= kDjClipCount; ++i) put(bytes, 4 + 4 * i, static_cast<std::uint32_t>(0x120 + i * 0x900));
  return bytes;
}

constexpr std::uint64_t kEntryBytes = 0x120 + kDjClipCount * 0x900;

void theClipsAreTheRangesBetweenTheOffsets() {
  const auto clips = readDjPackageHead(head(), kEntryBytes);
  CHECK(clips.ok() && clips.value.size() == kDjClipCount);
  if (!clips.ok()) return;
  CHECK(clips.value[0].offset == 0x120 && clips.value[0].bytes == 0x900 && clips.value[0].blocks() == 2);
  CHECK(clips.value[69].offset == 0x120 + 69 * 0x900 && clips.value[69].bytes == 0x900);
  kamata::assets::DjClip exact{0, 0x800};
  CHECK(exact.blocks() == 1);
}

void aBadHeadIsRefused() {
  CHECK(!readDjPackageHead(std::vector<std::uint8_t>(kDjPackageHeadBytes - 1, 0), kEntryBytes).ok());   // short
  CHECK(!readDjPackageHead(head(), kEntryBytes - 0x100).ok());                                           // the last clip ends past the entry
  auto backwards = head();
  put(backwards, 8, 0x120);   // clip 0 is empty
  CHECK(!readDjPackageHead(backwards, kEntryBytes).ok());
  auto unaligned = head();
  put(unaligned, 8, 0x9A0);   // clip 0 is not whole rows
  CHECK(!readDjPackageHead(unaligned, kEntryBytes).ok());
}

}  // namespace

int main() {
  theClipsAreTheRangesBetweenTheOffsets();
  aBadHeadIsRefused();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("assets_dj_package: all checks passed\n");
  return 0;
}
