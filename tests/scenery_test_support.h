#pragma once
// What the scenery tests share: bytes of the pack's entries made from numbers given in the test (a hierarchy and its rest pose, the two kinds of track) and a pack that holds them. No byte of the game is in
// any of it; the real pack is read by the disc test (scenery_disc_test.cpp).
#include <array>
#include <bit>
#include <cstdint>
#include <vector>

#include "core/byte_io.h"

namespace kamata::scenery_test {

using Bytes = std::vector<std::uint8_t>;

inline void putFloat(core::ByteWriter& out, float value) { out.u32(std::bit_cast<std::uint32_t>(value)); }

// A hierarchy entry: the bone count, three unread words, the parents, the flags (16-bit words).
inline Bytes hierarchy(const std::vector<int>& parents, const std::vector<int>& translated) {
  core::ByteWriter out;
  out.u16(static_cast<std::uint16_t>(parents.size()));
  for (int i = 0; i < 3; ++i) out.u16(0);
  for (const int parent : parents) out.u16(static_cast<std::uint16_t>(parent));
  for (const int flag : translated) out.u16(static_cast<std::uint16_t>(flag));
  return out.release();
}

// A rest pose: 0x10 bytes of header, then four floats a bone.
inline Bytes restPose(const std::vector<std::array<float, 4>>& bones) {
  core::ByteWriter out;
  for (int i = 0; i < 4; ++i) out.u32(0);
  for (const auto& bone : bones)
    for (const float lane : bone) putFloat(out, lane);
  return out.release();
}

// A rotation track: bones, frames, two unread words, then the triples of every frame in turn.
inline Bytes rotationTrack(unsigned bones, unsigned frames, const std::vector<std::uint16_t>& words) {
  core::ByteWriter out;
  out.u16(static_cast<std::uint16_t>(bones));
  out.u16(static_cast<std::uint16_t>(frames));
  out.u16(0);
  out.u16(0);
  for (const std::uint16_t word : words) out.u16(word);
  return out.release();
}

// A translation track: triples a frame, frames, two unread words, eight bytes of padding, the base, the scale, then the signed words.
inline Bytes translationTrack(unsigned triples, unsigned frames, std::array<float, 3> base, float scale, const std::vector<std::int16_t>& words) {
  core::ByteWriter out;
  out.u16(static_cast<std::uint16_t>(triples));
  out.u16(static_cast<std::uint16_t>(frames));
  out.u16(0);
  out.u16(0);
  out.u32(0);
  out.u32(0);
  for (const float lane : base) putFloat(out, lane);
  putFloat(out, scale);
  for (const std::int16_t word : words) out.u16(static_cast<std::uint16_t>(word));
  return out.release();
}

// A pack of `entries`: the count, each entry's start (an empty entry starts where the next one does, as the game's aliases do; `flags` are or-ed into the low two bits), then the entries 4-aligned.
inline Bytes pack(const std::vector<Bytes>& entries, const std::vector<std::uint32_t>& flags = {}) {
  const std::size_t table = 4 + 4 * entries.size();
  std::vector<std::uint32_t> starts;
  Bytes body;
  for (const Bytes& entry : entries) {
    starts.push_back(static_cast<std::uint32_t>(table + body.size()));
    body.insert(body.end(), entry.begin(), entry.end());
    while (body.size() % 4 != 0) body.push_back(0);
  }
  core::ByteWriter out;
  out.u32(static_cast<std::uint32_t>(entries.size()));
  for (std::size_t i = 0; i < starts.size(); ++i) out.u32(starts[i] | (i < flags.size() ? flags[i] : 0u));
  Bytes bytes = out.release();
  bytes.insert(bytes.end(), body.begin(), body.end());
  return bytes;
}

}  // namespace kamata::scenery_test
