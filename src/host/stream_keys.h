#pragma once
// How the host names what a stream slot plays (docs/behaviour/audio-host.md 8): the mixer opens a stream by one number, the key. A disc stream's key is its archive entry; a clip of the
// table of sounds has the key `kClipKeyBase` plus its place in `SoundData::clips`; a clip of the music player's DJ package (a memory clip, `sim::StreamMemoryClip`) has a key in `kPackageClipKeyBase`'s range that
// says where it lies in the package: its place and its blocks of 0x800 bytes. The adapter makes the keys from the events, the assets hold what they name. Plain numbers, no layer.
#include <cstdint>

namespace kamata::host {

// No archive entry is this large (the disc has about 1,100), so the kinds of key never meet: entries below `kPackageClipKeyBase`, package clips below `kClipKeyBase`.
inline constexpr std::uint32_t kClipKeyBase = 0x80000000u;
inline constexpr std::uint32_t kPackageClipKeyBase = 0x40000000u;

constexpr std::uint32_t streamKeyOfEntry(std::uint32_t entry) { return entry; }
constexpr std::uint32_t streamKeyToEntry(std::uint32_t key) { return key; }   // (an entry's key is the entry: `key < kPackageClipKeyBase`)
constexpr std::uint32_t streamKeyOfClip(std::uint32_t clip) { return kClipKeyBase + clip; }

// A package clip: `place` bytes from the package's start (a multiple of 0x20, below 128 MB: the DJ package's clips start at 0x120 plus whole blocks) and `blocks` blocks of 0x800 bytes (1 to 255). The key packs
// the place in units of 0x20 above the blocks.
inline constexpr std::uint32_t kPackagePlaceUnit = 0x20, kPackageBlockBytes = 0x800, kPackageMaxBlocks = 0xFF;
constexpr bool packageClipFits(std::uint32_t place, std::uint32_t blocks) {
  return place % kPackagePlaceUnit == 0 && place / kPackagePlaceUnit < (1u << 22) && blocks > 0 && blocks <= kPackageMaxBlocks;
}
constexpr std::uint32_t streamKeyOfPackageClip(std::uint32_t place, std::uint32_t blocks) { return kPackageClipKeyBase | (place / kPackagePlaceUnit) << 8 | blocks; }
constexpr bool isPackageClipKey(std::uint32_t key) { return key >= kPackageClipKeyBase && key < kClipKeyBase; }
constexpr std::uint32_t packageClipPlace(std::uint32_t key) { return ((key - kPackageClipKeyBase) >> 8) * kPackagePlaceUnit; }
constexpr std::uint32_t packageClipBytes(std::uint32_t key) { return (key & 0xFFu) * kPackageBlockBytes; }

}  // namespace kamata::host
