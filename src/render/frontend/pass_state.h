#pragma once
// The state a scene draw is made with, in named values: the blend equation, the alpha test and what it does to the pixels that fail it, the depth test, the write masks, the mark the draw
// leaves in the picture's alpha, the test against that mark, the texture function and the unit of the vertex colour. One `PassState` serves every draw of the scene: a car's part
// (docs/behaviour/car-draw-passes.md 5; plan docs/status/k3b-car-state-model.md 3), a course range, a sky record and, as the plan's packages land, the billboards, props, objects and effects
// (docs/K3B_GATE_PLAN.md U1). The original sets these per pass with its graphics chip's registers; they are converted here at load, from the pass's behaviour and the lifted material, and no
// register word is kept. `material.h` makes them (`convertCourseMaterial`, `convertSkyMaterial`, `convertCarMaterial`). The enums are the renderer's own, like `Filter` and `Wrap`
// (material.h): the frontend's model does not borrow the lifted data's types, so the one that states the model can change without the other.
#include <cstdint>

namespace kamata::render {

// A term of the blend equation (A - B) * factor + D: the draw's colour, the picture's, or nothing.
enum class BlendTerm : std::uint8_t { Source, Destination, Zero };
// The factor: the draw's alpha, the picture's alpha, or the fixed value (`BlendState::fixed`, 128 is 1.0).
enum class BlendFactor : std::uint8_t { SourceAlpha, DestinationAlpha, Fixed };

struct BlendState {
  bool enabled = false;  // off: the draw's colour replaces what is there
  BlendTerm a = BlendTerm::Source;
  BlendTerm b = BlendTerm::Destination;
  BlendFactor factor = BlendFactor::SourceAlpha;
  BlendTerm d = BlendTerm::Destination;
  std::uint8_t fixed = 0;
  bool operator==(const BlendState&) const = default;
};

enum class Compare : std::uint8_t { Never, Always, Less, LessEqual, Equal, GreaterEqual, Greater, NotEqual };
// What a pixel that fails the alpha test still writes: nothing, the colour and the alpha (not the depth), the depth alone, the colour without the alpha.
enum class AlphaFail : std::uint8_t { Keep, ColourOnly, DepthOnly, RgbOnly };

struct AlphaTestState {
  bool enabled = false;
  Compare compare = Compare::Always;
  std::uint8_t reference = 0;
  AlphaFail onFail = AlphaFail::Keep;
  bool operator==(const AlphaTestState&) const = default;
};

struct DepthState {
  Compare compare = Compare::GreaterEqual;  // greater is nearer
  bool write = true;
  bool operator==(const DepthState&) const = default;
};

// What is written: the colour, the alpha. The alpha written is the draw's with its top bit set when `markAlpha` is (the original's "alpha correction": the picture's alpha carries
// a mark the later draws test), and is never blended.
struct WriteState {
  bool colour = true;
  bool alpha = true;
  bool markAlpha = false;
  bool alphaBelowOne = false;   // the alpha a draw writes without marking it is below one (its top bit clear), so a draw that passes where the mark is clear leaves it clear: set only by the cinematic character's materials (D915)
  bool operator==(const WriteState&) const = default;
};

// The test of the picture's alpha mark before a pixel is drawn: off, pass where the mark is set, pass where it is clear.
enum class MarkTest : std::uint8_t { Off, PassWhereSet, PassWhereClear };

// How the texture's colour combines with the vertex colour: the product, or the texture's colour alone.
enum class TextureFunction : std::uint8_t { Modulate, Decal };

// The unit of an untextured surface's vertex colour (a car's part, the course, the sky): 128 is 1.0 for the colour a texture is modulated with, and 255 is 1.0 for a colour that is drawn as it is.
enum class VertexColourUnit : std::uint8_t { Over128, Over255 };

// What a draw does to the picture: everything the executor's pipelines are made of (blend, tests, masks, mark). Two draws with equal output states share their pipelines.
struct OutputState {
  BlendState blend;
  AlphaTestState alphaTest;
  DepthState depth;
  WriteState write;
  MarkTest markTest = MarkTest::Off;

  bool operator==(const OutputState&) const = default;
};

// How a draw's colour is made, which only the pixel shader reads (the material table carries it): not part of what a pipeline is made of.
struct ShadeState {
  TextureFunction function = TextureFunction::Modulate;
  bool textureAlpha = false;  // the texture's alpha is read (otherwise the vertex's is used)
  VertexColourUnit vertexColour = VertexColourUnit::Over128;

  bool operator==(const ShadeState&) const = default;
};

struct PassState {
  OutputState output;
  ShadeState shade;

  bool operator==(const PassState&) const = default;
};

}  // namespace kamata::render
