#pragma once
// How a lifted mesh is to be drawn, as the game's model data states it, in native terms: the texture the draw samples, how it is
// filtered and wrapped, the blend, the alpha and depth tests. The data states them as writes to the registers of the original's
// graphics chip (docs/formats/COURSE_MODEL.md, 5); they are converted here, at load, and the registers are not kept: a Material
// holds named values and no register word (material_state.h makes them from the register writes).
#include <compare>
#include <cstdint>

#include "assets/geometry/texture_key.h"

namespace kamata::assets::geometry {

enum class TextureFunction : std::uint8_t { Modulate, Decal, Highlight, HighlightAlpha };

enum class MinFilter : std::uint8_t { Nearest, Linear, NearestMipNearest, NearestMipLinear, LinearMipNearest, LinearMipLinear };

struct Sampling {
  bool magnifyLinear = false;
  MinFilter minify = MinFilter::Nearest;
  std::uint8_t maxMipLevel = 0;
  bool lodFromBias = false;      // the level of detail is the fixed bias, not computed from the slope
  std::uint8_t lodShift = 0;
  float lodBias = 0.0f;
  bool automaticMipBase = false;  // the mip levels' addresses follow from the texture's own (not given by the stream)

  auto operator<=>(const Sampling&) const = default;
};

enum class WrapMode : std::uint8_t { Repeat, Clamp, RegionClamp, RegionRepeat };

struct Wrap {
  WrapMode u = WrapMode::Repeat;
  WrapMode v = WrapMode::Repeat;
  std::uint16_t minU = 0, maxU = 0, minV = 0, maxV = 0;  // the region, in texels, of the region modes

  auto operator<=>(const Wrap&) const = default;
};

enum class ColourSource : std::uint8_t { Source, Destination, Zero };
enum class AlphaSource : std::uint8_t { Source, Destination, Fixed };

// The blend equation ((a - b) * c + d), with 128 as 1.0 for the fixed alpha. Applies to a draw whose primitive says blended.
struct Blend {
  ColourSource a = ColourSource::Source;
  ColourSource b = ColourSource::Destination;
  AlphaSource c = AlphaSource::Source;
  ColourSource d = ColourSource::Destination;
  std::uint8_t fixedAlpha = 0;

  auto operator<=>(const Blend&) const = default;
};

enum class Compare : std::uint8_t { Never, Always, Less, LessEqual, Equal, GreaterEqual, Greater, NotEqual };
enum class AlphaFail : std::uint8_t { Keep, ColourOnly, DepthOnly, RgbOnly };
enum class DepthCompare : std::uint8_t { Never, Always, GreaterEqual, Greater };

struct AlphaTest {
  bool enabled = false;
  Compare function = Compare::Always;
  std::uint8_t reference = 0;
  AlphaFail onFail = AlphaFail::Keep;

  auto operator<=>(const AlphaTest&) const = default;
};

struct DepthTest {
  bool enabled = false;
  DepthCompare function = DepthCompare::GreaterEqual;  // greater depth is nearer

  auto operator<=>(const DepthTest&) const = default;
};

struct DestinationAlphaTest {
  bool enabled = false;
  bool passWhenSet = false;

  auto operator<=>(const DestinationAlphaTest&) const = default;
};

struct Primitive {
  bool gouraud = false;
  bool textured = false;
  bool fogged = false;
  bool blended = false;
  bool antialiased = false;

  auto operator<=>(const Primitive&) const = default;
};

struct Material {
  Primitive primitive;
  TextureKey texture;  // meaningful when primitive.textured
  TextureFunction function = TextureFunction::Modulate;
  bool textureHasAlpha = false;
  Sampling sampling;
  Wrap wrap;
  Blend blend;
  AlphaTest alphaTest;
  DepthTest depthTest;
  DestinationAlphaTest destinationAlpha;

  auto operator<=>(const Material&) const = default;
};

}  // namespace kamata::assets::geometry
