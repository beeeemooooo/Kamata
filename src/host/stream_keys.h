#pragma once
// How the host names what a stream slot plays (docs/behaviour/audio-host.md 8): the mixer opens a stream by one number, the key. A disc stream's key is its archive entry; a clip of the
// table of sounds has the key `kClipKeyBase` plus its place in `SoundData::clips`. The adapter makes the keys from the events, the assets hold what they name. Plain numbers, no layer.
#include <cstdint>

namespace kamata::host {

// No archive entry is this large (the disc has about 1,100), so the two kinds of key never meet.
inline constexpr std::uint32_t kClipKeyBase = 0x80000000u;

constexpr std::uint32_t streamKeyOfEntry(std::uint32_t entry) { return entry; }
constexpr std::uint32_t streamKeyToEntry(std::uint32_t key) { return key; }   // (an entry's key is the entry: `key < kClipKeyBase`)
constexpr std::uint32_t streamKeyOfClip(std::uint32_t clip) { return kClipKeyBase + clip; }

}  // namespace kamata::host
