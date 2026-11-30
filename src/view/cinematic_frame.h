#pragma once
// The opening cinematic's picture of one tick, as plain data (docs/behaviour/cinematic.md 3; D824): what `ui::CinematicScreen` hands to the renderer. Like `TitleFrame` it holds the arguments of the game's calls for
// the tick (read in Ghidra's decompilation of `0x23E3C8` and `0x233240`), never a graphics type and never a pointer. `ui` fills it from the cinematic's machine; `render` decides what the arguments mean.
//
// Units. Screen positions are the original's 640 x 448 screen in pixels. The camera is `CameraFacts` as the race's (camera-to-world rows, the eye in row 3, the game's y down). Alphas are the game's bytes: 0x80 is 1.0.
//
// What the game draws on a tick (docs/behaviour/cinematic.md 3.1), in `0x23E3C8`'s order: for a 3D shot (`flags & 3`) the tick of `0x233240`: a pre-roll tick draws the letterbox's bars and nothing else (`0x23CEB0`), a
// main tick the bars (`0x23D408`), the colour grade (`0x2478C0`), the depth of field (`0x240CA0`), the flash (`0x23CC88`) and the scene (the city's model of `sceneChunk` seen from `camera`); then the cars of `cars`
// (`flags & 2`), and for a card (`flags & 8`) the card's counter `0x235F00`. The card's, the banner's and the effects' pictures are the next slices'.
//
// A card (`flags & 8`) draws the draw arguments of `0x2456C8` in `cardPrimitives` (version 4; docs/behaviour/cinematic.md 4.6).
//
// Pictures (version 5). The game's draws name a picture by a TEX0 register, a place in the chip's memory; no register is in the frame. `assets` plays the cards' and the flare's chains once at load and converts every texture the
// registers name to an RGBA8 picture (`assets::CinematicTextures`, docs/formats/CINEMATIC.md 6.5); the frame names it by its index in that set, `picture`, `kCinematicNoPicture` for none. The picture the card is drawing (the bars'
// source) is not in the set: a primitive says so with `CinematicCardSource::PreviousFrame`. Cards and flare sample their pictures bilinear and clamped both ways.
//
// Every change bumps `kCinematicFrameVersion`.
#include <array>
#include <cstdint>
#include <vector>

#include "view/cinematic_character_facts.h"
#include "view/view_facts.h"

namespace kamata::view {

inline constexpr std::uint32_t kCinematicFrameVersion = 8;   // 8: a particle carries its world positions and alpha, which the scene draws as sparks (the sparks' depth fix); 7: the rings' steps as screen quads and `ringPicture` (D883); 6: `CinematicNoPicture`, the cards' pictures and sources (D890); 5: `carRigs`, the two cars' bone matrices (D877); 4: the merge of 3: `character` (D875) and 3: the flare and particles (D857 to D862); 2: `lens`

inline constexpr std::uint16_t kCinematicNoPicture = 0xFFFF;

enum class CinematicPhase : std::uint8_t {
  Setup,    // the set-up ticks `0x23DF50` (the targets, the pack's relocation, the stream's preparation and its poll): nothing of the cinematic is drawn
  Script,   // the script runs (`0x23E3C8`)
  Ended,    // the End step or Start ended it in this tick: nothing is drawn, `exit` says where the flow goes
};

enum class CinematicShot : std::uint8_t { None, Camera, Card };

enum class CinematicExit : std::uint8_t {
  None,
  Title,    // mode word `0x50002`: the End step and the Start skip (the End step's other branch, `0x60001`, is never taken: `0x334F00` is only ever stored zero)
};

enum class CinematicSound : std::uint8_t {
  PrepareStream,   // `0x2A1118(1, 1)`: the music stream 1 is prepared (set-up case 4)
  StartStream,     // `0x2A1360`: it is started, in the tick `0x2A1340` first says ready (set-up case 5)
  StopStream,      // `0x2A13A0` and `0x29A670`: at the End step or the skip
};

// The bars of `0x23D408` and `0x23CEB0` (the chip's words 0x7900 to 0x7A70 and 0x85B0 to 0x8700 about the offset 1936, a line of the field being two of ours): black, alpha 0x80, over the picture.
struct CinematicBar {
  float topLine = 0.0f, bottomLine = 0.0f;   // in the 448-line screen
};
inline constexpr std::array<CinematicBar, 2> kCinematicBars{{{0.0f, 46.0f}, {406.0f, 448.0f}}};

// `0x2478C0`'s arguments (docs/formats/CINEMATIC.md 5.2): the renderer's grade facts (`on` is the scene's to set).
using CinematicGrade = ColourGradeFacts;

// Shot 1's banner "RIDGE CITY FM76.5MHz" (`0x23BDA8`, section 0x93 of the character pack, 512 x 56 texels): a quad at this place of the 640 x 448 screen, white modulated, with `bannerAlpha`. The chip's words are x 0x7580 and
// y 0x7F20 about the offset (1728, 1936) and a field line being two of ours: x 152, y 196; the right edge is 24 columns past the screen's 640 [code; the oracle's frames put the text there].
struct CinematicBannerRect {
  float x = 152.0f, y = 196.0f, width = 512.0f, height = 56.0f;
};
inline constexpr CinematicBannerRect kCinematicBanner{};

// Shot 37's rings (`0x245AF8`, docs/behaviour/cinematic.md 4.2): 9 rings of 32 particles, each particle four steps. A step is one sprite of the 16 by 16 ring picture (`ringPicture`, texels 0.5 to 15.5 of it, bilinear and
// clamped), in the 640 x 448 screen as pixels: the corners (x0, y0) and (x1, y1) of the game's two vertices (a line of the field being two of ours; a corner may lie past the screen). The ring has its alpha (0 to 0x80) and its
// colour (red, green, blue); a sprite is the picture modulated by them, added to what is under it (the chip's ALPHA 0x48, no depth test).
struct CinematicRingSprite {
  float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
};
struct CinematicRingParticle {
  std::array<CinematicRingSprite, 4> steps{};
};
struct CinematicRing {
  std::uint8_t alpha = 0;
  std::array<std::uint8_t, 3> colour{};
  std::array<CinematicRingParticle, 32> particles{};
};

// One particle of shots 13 and 36 (`0x2A2EF0`, docs/behaviour/cinematic.md 4.4): three anti-aliased Gouraud lines of context 2, (0,1), (2,3) and (4,5), alpha-blended with the ALPHA register (Cs * As) + Cd (value 0x48; the
// game restores 0x44 after the pass). A vertex is a screen position in the 640 x 448 screen (a column is the chip's 1/16 of a column, a line of the field two of ours), the depth the chip takes (an integer) and the colour
// bytes (0x80 is 1.0, the alpha too). The head and the tail are the particle's newest and oldest positions, which the game projects with a clip matrix of its own.
struct CinematicParticleVertex {
  float x = 0.0f, y = 0.0f;
  std::int32_t depth = 0;
  std::array<std::uint8_t, 4> colour{};
};
// `head`, `middle` and `tail` are the particle's three world positions and `alpha` its brightness byte (the game's arrays at the draw, before a respawn resets the alpha), what the vertices were projected from. The scene draws the
// particle from these, through the scene's camera, as a spark (`render::detail::addCinematicSparkDraws`): the same three lines, depth tested against the cars; the `vertices` are the game's own projection (the lockstep tests', the
// V5 reference) and the scene draws nothing from them.
struct CinematicParticle {
  std::array<CinematicParticleVertex, 6> vertices{};
  std::array<float, 3> head{}, middle{}, tail{};
  std::uint8_t alpha = 0;
};

// One picture of shot 2's flare (`0x23C728`, docs/behaviour/cinematic.md 4.5): a textured triangle fan of 8 triangles about the centre, additive. The fan's vertices are the centre and then the points (0, -h), (-w, -h), (-w, 0), (-w, h), (0, h), (w, h), (w, 0),
// (w, -h) and (0, -h) about it; the texels (u, v) of the 64 x 64 picture in 1/16 are (1016, 1016) at the centre, (1016, 8) at the middle of the top and the bottom edges, (8, 1016) at the middle of the left and right edges and (8, 8) at the corners. The colour is
// (red, green, blue) at alpha 0x80 modulating the texture; the ALPHA register is (Cs * FIX) + Cd with the fixed value `strength` (of 128), context 2, no depth test and no depth write, and the texture is the picture `picture`
// (the 64 x 64 texture the game's TEX0 register named).
struct CinematicFlareSprite {
  float x = 0.0f, y = 0.0f;               // the centre in the 640 x 448 screen (the chip's 12.4 words as pixels, a line of the field being two of ours)
  float halfWidth = 0.0f, halfHeight = 0.0f;
  std::array<std::uint8_t, 3> colour{};
  std::uint8_t strength = 0;
  std::uint16_t picture = kCinematicNoPicture;
};

// One vertex of a card's primitive (`0x2456C8`, docs/behaviour/cinematic.md 4.6): a place in the 640 x 448 screen (the chip's 12.4 words as pixels, a line of the field being two of ours; the places are the low 16 bits of the
// game's words, so a place may lie past the screen), the texel (u, v) of the primitive's picture (the chip's 12.4 words as texels; 0 when the primitive has no picture), the colour bytes (red, green, blue, alpha; 0x80 is 1.0)
// and `kick`: false when the chip's vertex has its drawing-kick-disable bit set, so no triangle ends at it (the grid's cells that lie behind the camera or outside its window).
struct CinematicCardVertex {
  float x = 0.0f, y = 0.0f;
  float u = 0.0f, v = 0.0f;
  std::array<std::uint8_t, 4> colour{};
  bool kick = true;
};

// How a card's primitive is blended with what is under it (the ALPHA_2 register the game leaves set): `None` for the primitives of a PRIM word without alpha blending, then the three values the code writes: 0x48 `Additive`
// (Cs * As + Cd: the state `0x243038` sets and every pass restores), 0x42 `Subtractive` (Cd - Cs * As: the dark fades `0x243250`) and 0x44 `Normal` ((Cs - Cd) * As + Cd: the bars, and card 4's one picture).
enum class CinematicCardBlend : std::uint8_t { None, Additive, Subtractive, Normal };

// `Strip` is a triangle strip of the vertices (the gradient quad, the grid's 15 strips of 44 vertices), `Sprite` a rectangle from its first vertex to its second.
enum class CinematicCardShape : std::uint8_t { Strip, Sprite };

// What a card's primitive takes its texels from: `None` for the gradient and the fades, `Picture` for a texture of the set (`picture`; the vertices' u and v are texels of it), `PreviousFrame` for the bars: the frame buffer the card is drawing into (the game's register names the buffer `0x346EC0`; [measured] the oracle's frames agree with the bars reading what the primitives before them left, docs/behaviour/cinematic.md 4.7), whose texels u and v also are.
enum class CinematicCardSource : std::uint8_t { None, Picture, PreviousFrame };

// One draw of a card, in the game's order. The texture mode (bilinear, clamped both ways), the test (alpha not equal to zero, no depth write) and the scissor (columns 0 to 639, field lines 23 to 204) are the state `0x243038`
// sets for every primitive of a card and are not repeated here.
struct CinematicCardPrimitive {
  CinematicCardShape shape = CinematicCardShape::Strip;
  CinematicCardBlend blend = CinematicCardBlend::None;
  CinematicCardSource source = CinematicCardSource::None;
  std::uint16_t picture = kCinematicNoPicture;   // when `source` is Picture
  std::vector<CinematicCardVertex> vertices;
};

// A car rig's ten skin matrices at the tick's counter (`0x235BA8` copies them to `0x1DE65B0` and `0x1DE6840`, `0x23E870` into the race's draw record): the frames the car draw puts its parts at, in the world (docs/behaviour/cinematic.md 3.8).
inline constexpr std::size_t kCinematicRigBones = 10;
struct CinematicCarRig {
  bool drawn = false;                              // the shot draws this car and this tick has a scene
  std::array<core::Mat4, kCinematicRigBones> bones{};
};

struct CinematicFrame {
  CinematicPhase phase = CinematicPhase::Setup;
  std::uint32_t tick = 0;              // the screen's own tick: calls of `step` since the screen was made (0 on the first), set-up ticks included
  CinematicShot shotKind = CinematicShot::None;
  std::uint8_t shot = 0;               // the shot number the script started last
  std::uint32_t shotTick = 0;          // ticks of the shot before this one (0 on its first)
  bool preroll = false;                // a pre-roll tick of the shot (bars only)
  std::uint16_t flags = 0;             // the script's flags word
  std::uint8_t sceneChunk = 0;         // 0 to 9: the model and the sky the 3D picture draws
  std::uint8_t cars = 0;               // bit 0 the first car, bit 1 the second are drawn
  std::array<CinematicCarRig, 2> carRigs;   // the cars of `cars`, drawn on a main tick of a 3D shot
  std::uint8_t card = 0;               // the card's number (0 to 4) while `shotKind` is Card
  std::uint16_t cardCounter = 0;       // the card's own counter `0x334EC4` as `0x235F00` passes it to `0x2456C8` (0 on the card's first tick)
  std::uint8_t view = 0;               // the word `0x333BF0`: 0 to 3, which per-shot tables (DoF and grade) are in use
  bool scene = false;                  // a main tick of a 3D shot: the scene, the grade, the depth of field and the flash are drawn
  bool letterbox = false;              // the bars are drawn (every tick of a 3D shot, the pre-roll's too)
  CameraFacts camera;                  // posed on a main tick of a 3D shot, the identity otherwise
  float lens = 0.0f;                   // the camera row's lens (`0x1DE0CB0`): the fog's ramp is made from it (`0x21B098`); 0 when the tick has no scene
  float heading = 0.0f;                // `0x1DE6D44`: the camera's heading, atan2(dx, dz) of its direction (the course draw's octant)
  DepthOfFieldFacts depthOfField;      // roundTrips 0 when none
  CinematicGrade grade;
  CinematicCharacterFacts character;   // the character of a 3D shot that has one, at the shot's counter (the camera row this tick consumed); `present` false otherwise
  std::uint8_t bannerAlpha = 0;         // shot 1's banner (`kCinematicBanner`): 0 none
  std::vector<CinematicRing> rings;     // shot 37's rings while they draw (empty otherwise)
  std::uint16_t ringPicture = kCinematicNoPicture;   // the picture of the rings' sprites
  std::vector<CinematicFlareSprite> flare;     // shot 2's flare: 14 pictures a tick, the last at the light itself (empty in the other shots)
  std::vector<CinematicCardPrimitive> cardPrimitives;   // the card's draws (`0x2456C8` up to the grade's pass), in order, on the ticks `0x235F00` runs
  std::vector<CinematicParticle> particles;   // shots 13 and 36: the particles drawn in this tick, in the game's order (emitter, then slot)
  std::uint8_t ringFlashAlpha = 0;      // shot 37's white flash over the screen (`0x245F10`): 0 none, else a white quad of this alpha (0x80 is opaque)
  std::uint8_t flashStrength = 0;      // 0: no flash; else white added with this fixed alpha (`0x23CC88`: ALPHA (Cs * FIX) + Cd)
  std::vector<std::uint8_t> chains;    // the pack words the script's SendChain steps sent this tick
  std::vector<CinematicSound> sounds;
  CinematicExit exit = CinematicExit::None;
  bool done() const { return exit != CinematicExit::None; }
};

}  // namespace kamata::view
