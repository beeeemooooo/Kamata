#include "assets/geometry/material_state.h"

#include <cstdio>

namespace kamata::assets::geometry {
namespace {

// The registers a model stream writes, by the address of its A+D packet (the context-1 and context-2 copies are the same
// register for a model: a stream uses one of them).
constexpr std::uint8_t kTexture1 = 0x06, kTexture2 = 0x07, kWrap1 = 0x08, kWrap2 = 0x09;
constexpr std::uint8_t kSampling1 = 0x14, kSampling2 = 0x15, kTextureFormat1 = 0x16, kTextureFormat2 = 0x17;
constexpr std::uint8_t kAlpha1 = 0x42, kAlpha2 = 0x43, kTest1 = 0x47, kTest2 = 0x48;

// The bits of the texture register that the texture-format write replaces: the pixel format and the palette fields.
constexpr std::uint64_t kFormatBits = (std::uint64_t{0x3F} << 20) | (std::uint64_t{0x7FFFFFF} << 37);

constexpr std::uint64_t bits(std::uint64_t value, unsigned from, unsigned count) { return (value >> from) & ((std::uint64_t{1} << count) - 1); }

core::Status refuse(const char* what, std::uint64_t value, std::uint64_t field) {
  char text[128];
  std::snprintf(text, sizeof text, "%s: value %llu (register 0x%llX) is not one the converter names", what,
                static_cast<unsigned long long>(field), static_cast<unsigned long long>(value));
  return core::failed(text);
}

core::Status decodeFormat(std::uint64_t psm, TexelFormat& out) {
  switch (psm) {
    case 0: out = TexelFormat::Rgba32; return core::done();
    case 1: out = TexelFormat::Rgb24; return core::done();
    case 2: out = TexelFormat::Rgba16; return core::done();
    case 10: out = TexelFormat::Rgba16Alternate; return core::done();
    case 19: out = TexelFormat::Indexed8; return core::done();
    case 20: out = TexelFormat::Indexed4; return core::done();
    case 27: out = TexelFormat::Indexed8High; return core::done();
    case 36: out = TexelFormat::Indexed4HighLow; return core::done();
    case 44: out = TexelFormat::Indexed4HighHigh; return core::done();
    default: return refuse("texture pixel format", psm, psm);
  }
}

core::Status decodePaletteFormat(std::uint64_t psm, PaletteFormat& out) {
  switch (psm) {
    case 0: out = PaletteFormat::Rgba32; return core::done();
    case 2: out = PaletteFormat::Rgba16; return core::done();
    case 10: out = PaletteFormat::Rgba16Alternate; return core::done();
    default: return refuse("palette pixel format", psm, psm);
  }
}

core::Status decodeTexture(std::uint64_t value, Material& m) {
  TextureKey& key = m.texture;
  key.base = static_cast<std::uint16_t>(bits(value, 0, 14));
  key.bufferWidth = static_cast<std::uint8_t>(bits(value, 14, 6));
  if (auto s = decodeFormat(bits(value, 20, 6), key.format); !s.ok()) return s;
  key.widthLog2 = static_cast<std::uint8_t>(bits(value, 26, 4));
  key.heightLog2 = static_cast<std::uint8_t>(bits(value, 30, 4));
  m.textureHasAlpha = bits(value, 34, 1) != 0;
  m.function = static_cast<TextureFunction>(bits(value, 35, 2));
  key.paletteBase = static_cast<std::uint16_t>(bits(value, 37, 14));
  if (auto s = decodePaletteFormat(bits(value, 51, 4), key.paletteFormat); !s.ok()) return s;
  key.paletteLinear = bits(value, 55, 1) != 0;
  key.paletteOffset = static_cast<std::uint8_t>(bits(value, 56, 5));
  return core::done();
}

core::Status decodeSampling(std::uint64_t value, Sampling& s) {
  s.lodFromBias = bits(value, 0, 1) != 0;
  s.maxMipLevel = static_cast<std::uint8_t>(bits(value, 2, 3));
  s.magnifyLinear = bits(value, 5, 1) != 0;
  const std::uint64_t minify = bits(value, 6, 3);
  if (minify > 5) return refuse("minification filter", value, minify);
  s.minify = static_cast<MinFilter>(minify);
  s.automaticMipBase = bits(value, 9, 1) != 0;
  s.lodShift = static_cast<std::uint8_t>(bits(value, 19, 2));
  const auto raw = static_cast<std::int32_t>(bits(value, 32, 12));
  s.lodBias = static_cast<float>(raw >= 2048 ? raw - 4096 : raw) / 16.0f;  // a signed 12-bit number with 4 fraction bits
  return core::done();
}

Wrap decodeWrap(std::uint64_t value) {
  Wrap w;
  w.u = static_cast<WrapMode>(bits(value, 0, 2));
  w.v = static_cast<WrapMode>(bits(value, 2, 2));
  w.minU = static_cast<std::uint16_t>(bits(value, 4, 10));
  w.maxU = static_cast<std::uint16_t>(bits(value, 14, 10));
  w.minV = static_cast<std::uint16_t>(bits(value, 24, 10));
  w.maxV = static_cast<std::uint16_t>(bits(value, 34, 10));
  return w;
}

core::Status decodeBlend(std::uint64_t value, Blend& b) {
  const std::uint64_t a = bits(value, 0, 2), bb = bits(value, 2, 2), c = bits(value, 4, 2), d = bits(value, 6, 2);
  if (a > 2) return refuse("blend colour A", value, a);
  if (bb > 2) return refuse("blend colour B", value, bb);
  if (c > 2) return refuse("blend alpha C", value, c);
  if (d > 2) return refuse("blend colour D", value, d);
  b.a = static_cast<ColourSource>(a);
  b.b = static_cast<ColourSource>(bb);
  b.c = static_cast<AlphaSource>(c);
  b.d = static_cast<ColourSource>(d);
  b.fixedAlpha = static_cast<std::uint8_t>(bits(value, 32, 8));
  return core::done();
}

void decodeTest(std::uint64_t value, Material& m) {
  m.alphaTest.enabled = bits(value, 0, 1) != 0;
  m.alphaTest.function = static_cast<Compare>(bits(value, 1, 3));
  m.alphaTest.reference = static_cast<std::uint8_t>(bits(value, 4, 8));
  m.alphaTest.onFail = static_cast<AlphaFail>(bits(value, 12, 2));
  m.destinationAlpha.enabled = bits(value, 14, 1) != 0;
  m.destinationAlpha.passWhenSet = bits(value, 15, 1) != 0;
  m.depthTest.enabled = bits(value, 16, 1) != 0;
  m.depthTest.function = static_cast<DepthCompare>(bits(value, 17, 2));
}

std::string hex64(std::uint64_t value) {
  char text[24];
  std::snprintf(text, sizeof text, "0x%016llX", static_cast<unsigned long long>(value));
  return text;
}

}  // namespace

PrimitiveWord decodePrimitive(std::uint32_t attributes) {
  PrimitiveWord word;
  word.type = attributes & 7u;
  word.primitive.gouraud = (attributes >> 3) & 1u;
  word.primitive.textured = (attributes >> 4) & 1u;
  word.primitive.fogged = (attributes >> 5) & 1u;
  word.primitive.blended = (attributes >> 6) & 1u;
  word.primitive.antialiased = (attributes >> 7) & 1u;
  return word;
}

core::Status MaterialState::write(std::uint8_t registerAddress, std::uint64_t value) {
  switch (registerAddress) {
    case kTexture1:
    case kTexture2: texture_ = value; haveTexture_ = true; return core::done();
    case kTextureFormat1:
    case kTextureFormat2: texture_ = (texture_ & ~kFormatBits) | (value & kFormatBits); return core::done();
    case kWrap1:
    case kWrap2: wrap_ = value; return core::done();
    case kSampling1:
    case kSampling2: sampling_ = value; return core::done();
    case kAlpha1:
    case kAlpha2: alpha_ = value; return core::done();
    case kTest1:
    case kTest2: test_ = value; return core::done();
    default: {
      char text[96];
      std::snprintf(text, sizeof text, "a write to register 0x%02X, which the converters do not hold (value %s)", registerAddress, hex64(value).c_str());
      return core::failed(text);
    }
  }
}

core::Outcome<Material> MaterialState::material(std::uint32_t attributes) const {
  using Result = core::Outcome<Material>;
  const PrimitiveWord word = decodePrimitive(attributes);
  Material m;
  m.primitive = word.primitive;
  if (auto s = decodeBlend(alpha_, m.blend); !s.ok()) return Result::failure(s.error);
  decodeTest(test_, m);
  if (m.primitive.textured) {
    if (!haveTexture_) return Result::failure("a textured draw before any texture register was written");
    if (auto s = decodeTexture(texture_, m); !s.ok()) return Result::failure(s.error + " (texture register " + hex64(texture_) + ")");
    if (auto s = decodeSampling(sampling_, m.sampling); !s.ok()) return Result::failure(s.error);
    m.wrap = decodeWrap(wrap_);
  }
  if (!m.primitive.blended) m.blend = {};  // what a draw does not read does not tell two of them apart
  return Result::success(m);
}

}  // namespace kamata::assets::geometry
