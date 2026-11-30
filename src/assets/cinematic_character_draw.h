#pragma once
// How the cinematic's character is drawn, as plain facts the renderer can use without a model of the game's graphics chip (docs/formats/CINEMATIC.md 7.7, D851): the five draw modes of its parts (the blocks of register writes
// of the game's `0x232328`, decoded once into a blend equation, an alpha test, a depth test and mask) and the shadow's, the sampling every part uses, and each part's picture: the part's texture register matched to a picture of
// the character pack's two texture chains (sections 2 and 3) and converted to plain RGBA8. Nothing of the chip's registers or memory is kept.
//
// Colour is `(A - B) * C + D` over source, destination and zero, with the factor's alpha in the game's scale (0x80 is 1.0). A pixel whose alpha fails the test still writes its colour (and not its depth) when the failure
// action says so: that is how the character's cut-out edges draw.
//
// **The alpha scale** [assumed from the chip's modulate rule, not measured]. The textures' RGBA8 has alpha x255/128 (0x80 is 255), but `alphaTest.reference` and `blend.constant` are in the game's scale and the alpha they meet
// is the texel's alpha modulated by the vertex's: the lit colour's alpha is 255 (`ui::skinColours`), and modulation is `texel * vertex >> 7`, so the alpha the test and the blend see, in the game's scale, is the texel's RGBA8
// alpha value itself (0 to 255): compare it with `reference` and use `alpha / 128` (up to about 2) as the factor, not `alpha / 255`. A render that normalises to 0..1 first must scale `reference` by 255/128 and the factor by 2.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/cinematic_character.h"
#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kCharacterDrawParts = 44;
inline constexpr std::uint32_t kCharacterDrawModes = 6;   // 0 to 4 for the character's parts, 5 for the shadow (`0x233978`); mode 6 of `0x232328` is used by no part

enum class BlendInput : std::uint8_t { Source, Destination, Zero };
enum class BlendFactor : std::uint8_t { SourceAlpha, DestinationAlpha, Constant };
struct CharacterBlend {
  BlendInput a = BlendInput::Source, b = BlendInput::Destination, d = BlendInput::Destination;
  BlendFactor c = BlendFactor::SourceAlpha;
  std::uint8_t constant = 0;   // the factor when `c` is Constant, in the game's alpha scale (0x80 is 1.0)
};

enum class AlphaTestFunction : std::uint8_t { Never, Always, Less, LessEqual, Equal, GreaterEqual, Greater, NotEqual };
enum class AlphaFailAction : std::uint8_t { Keep, ColourAndAlphaOnly, DepthOnly, ColourOnly };   // what a pixel that fails the alpha test writes
struct CharacterAlphaTest {
  bool enabled = false;
  AlphaTestFunction function = AlphaTestFunction::Always;
  std::uint8_t reference = 0;   // in the game's alpha scale
  AlphaFailAction onFail = AlphaFailAction::Keep;
};

// The test against the alpha already in the picture (bit 7 of the destination's alpha): the shadow draws only where it is set.
struct CharacterDestinationAlphaTest {
  bool enabled = false;
  bool mustBeSet = false;
};

enum class DepthFunction : std::uint8_t { Never, Always, GreaterEqual, Greater };   // the game's depth grows towards the eye

struct CharacterDrawMode {
  CharacterBlend blend;
  CharacterAlphaTest alphaTest;
  CharacterDestinationAlphaTest destinationAlpha;
  bool depthTest = false;
  DepthFunction depthFunction = DepthFunction::Always;
  bool depthWrite = false;          // `ZBUF`'s mask is clear (the shadow's block writes none and keeps the parts')
  bool setDestinationAlpha = false; // `FBA`: the pixel's alpha bit 7 is written as 1 (what the shadow tests)
  bool constantColour = false;      // the shadow: every vertex has the colour below (red, green, blue, alpha). Its alpha of 0x50 has bit 7 clear, so a pixel the shadow darkens fails the destination-alpha test of the next
                                    // shadow triangle and darkens once
  std::array<std::uint8_t, 4> colour{};
};

// The draw mode `mode` (0 to 5); the default for a larger number.
const CharacterDrawMode& characterDrawMode(std::uint32_t mode);

// How every part is sampled (`TEX1` 0x60: linear in both magnification and minification; `CLAMP` 0: repeat in both directions) and how the colour of a vertex meets the picture (TEX0's TFX).
struct CharacterSampling {
  bool linearMagnify = true, linearMinify = true;
  bool repeatU = true, repeatV = true;
};
enum class TextureFunction : std::uint8_t { Modulate, Decal, Highlight, HighlightAlpha };

// One texture the parts sample, as plain RGBA8 (alpha 0x80 is 255): the top left `width` by `height` texels of one chain's atlas seen through one palette. A chain sends many small pictures to one buffer (an atlas, `x` and `y`
// being the corners the transfers name) and a part names the palette it is seen through, so several textures are views of one atlas; the part's texture coordinates are in texels of this texture and repeat over it.
struct CharacterPicture {
  std::uint32_t chain = 0;                 // the pack's section the atlas comes from: 2 or 3
  std::uint32_t paletteBlock = 0;          // the palette's block: the texture register's CBP
  bool own = false;                        // the picture is in a buffer of its own, not a cut of the atlas (section 2's 64 by 64 reflection map)
  std::uint32_t x = 0, y = 0;              // the corner of the atlas the texture is cut from: (0, 0) for a part's own texture, the picture's corner for a prelude or reflection texture
  std::uint32_t width = 0, height = 0;     // the texture register's size (a power of two)
  std::vector<std::uint8_t> rgba;          // width * height * 4
};

// A pass a part draws besides its own (docs/formats/CINEMATIC.md 7.9): the same geometry again with another texture and state. A **prelude** (the record `+8`) draws the strips with the part's own texture coordinates and vertex
// colours, a **reflection** (`+0xC`) with the environment coordinates (`skinEnvironment`, scaled by half of `width` by `height`) and the constant colour of `mode`.
struct CharacterExtraPass {
  bool present = false;
  CharacterDrawMode mode;       // `constantColour` and `colour` when the record sets the colour (the reflection's)
  std::int32_t picture = -1;    // index into `CinematicCharacterDraw::pictures`
  float width = 0.0f, height = 0.0f;
};

struct CharacterPartDraw {
  std::uint8_t mode = 0;                   // the draw mode (`characterDrawMode`)
  std::int32_t picture = -1;               // index into `CinematicCharacterDraw::pictures`, -1 none
  TextureFunction function = TextureFunction::Modulate;
  bool hasAlphaChannel = false;            // TEX0's TCC
  std::uint32_t width = 0, height = 0;     // the texture register's size (a power of two), which the part's texture coordinates are in texels of
  // The passes in the game's order (`0x22D810`; a part whose shot has `extraPassesOff` draws neither): the reflection over the whole part first; then, for each batch of strips, the prelude when there is one, and the
  // part's own pass.
  CharacterExtraPass environment, prelude;
};

struct CinematicCharacterDraw {
  std::vector<CharacterPicture> pictures;  // the distinct textures the parts and the shadow name, in the order of first use
  std::array<CharacterPartDraw, kCharacterDrawParts> parts{};   // section 0's 44 parts
  CharacterPartDraw shadowPart;            // section 1's part
  CharacterSampling sampling;
};

// Reads the pictures of sections 2 and 3, lays each chain's pictures into its atlas, and gives every part the texture its register names: the atlas of the chain that sent the palette the register's CBP names, cut to the register's
// size, seen through that palette. Observed: parts 34 to 43 take section 2's (two 512 by 512 pictures, one palette each), the others section 3's atlas of small pictures (the chains share one buffer in the chip and are sent one
// after the other; `0x22D390` sends the chain a part's record names after drawing the part, which this reading does not need). Refuses a palette no chain sent or two did, a texture coordinate outside the cut or on an
// atlas texel no picture covers, and a mode table that is not the executable's 44 halfwords of 0 to 4.
core::Outcome<CinematicCharacterDraw> readCinematicCharacterDraw(std::span<const std::uint8_t> pack, const CinematicCharacter& character, const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
