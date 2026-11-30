#include "assets/geometry/course_redraw_texture.h"

#include <array>

#include "assets/geometry/material_state.h"

namespace kamata::assets::geometry {
namespace {

constexpr std::size_t kInstructions = 6;
constexpr std::uint32_t kLoadUpper = 0x3C000000;    // lui r, imm (r in bits 16 to 20)
constexpr std::uint32_t kOrImmediate = 0x34000000;  // ori r, r, imm (r in bits 21 to 25 and 16 to 20)
constexpr std::uint32_t kShift16 = 0x00000438;      // dsll r, r, 16 (r in bits 16 to 20 and 11 to 15)
constexpr std::uint32_t kTextureRegister = 0x06;    // the register's address in an A+D packet
constexpr std::uint32_t kTexturedPrimitive = 1u << 4;

std::uint32_t word(const std::array<std::uint8_t, kInstructions * 4>& bytes, std::size_t index) {
  return std::uint32_t{bytes[4 * index]} | std::uint32_t{bytes[4 * index + 1]} << 8 | std::uint32_t{bytes[4 * index + 2]} << 16 | std::uint32_t{bytes[4 * index + 3]} << 24;
}

}  // namespace

core::Outcome<TextureKey> readRedrawTexture(FileSystem& files, const ReleaseInfo& release, RedrawSite site) {
  using Result = core::Outcome<TextureKey>;
  const std::uint32_t codeOffset = site == RedrawSite::Race ? release.geometry.redrawTextureCodeOffset : release.geometry.cinematicRedrawTextureCodeOffset;
  std::array<std::uint8_t, kInstructions * 4> bytes{};
  if (auto s = readExactly(files, release.bootExecutable, codeOffset, bytes); !s.ok()) return Result::failure("the redraw texture: " + s.error);
  const std::uint32_t w[kInstructions] = {word(bytes, 0), word(bytes, 1), word(bytes, 2), word(bytes, 3), word(bytes, 4), word(bytes, 5)};
  // One register carries the value through the six (v0 in the race's function, a2 in the cinematic's); the zero register would build nothing.
  const std::uint32_t r = (w[0] >> 16) & 0x1Fu;
  const std::uint32_t loadUpper = kLoadUpper | r << 16, orImmediate = kOrImmediate | r << 21 | r << 16, shift16 = kShift16 | r << 16 | r << 11;
  const bool shape = r != 0 && (w[0] & 0xFFFF0000u) == loadUpper && (w[1] & 0xFFFF0000u) == orImmediate && w[2] == shift16 && (w[3] & 0xFFFF0000u) == orImmediate &&
                     w[4] == shift16 && (w[5] & 0xFFFF0000u) == orImmediate;
  if (!shape) return Result::failure("the redraw texture: the instructions at the executable's offset are not the six that build the register value");
  const std::uint64_t value = (((std::uint64_t{w[0] & 0xFFFFu} << 16 | (w[1] & 0xFFFFu)) << 16 | (w[3] & 0xFFFFu)) << 16) | (w[5] & 0xFFFFu);

  MaterialState state;
  if (auto s = state.write(kTextureRegister, value); !s.ok()) return Result::failure("the redraw texture: " + s.error);
  auto material = state.material(kTexturedPrimitive);
  if (!material.ok()) return Result::failure("the redraw texture: " + material.error);
  return Result::success(material.value.texture);
}

}  // namespace kamata::assets::geometry
