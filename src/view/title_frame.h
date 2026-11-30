#pragma once
// The title screen's picture of one tick, as plain data (docs/behaviour/title-screen.md 5; D497): what `ui::TitleScreen` hands to the renderer. Like `LogoFrame`, it holds the arguments of the game's draw
// calls for the tick (read in Fukami's generated code and Ghidra's decompilation), never a graphics type and never a pointer. `ui` fills it from the title's state machine (`0x24EBB8`, its picture
// function `0x24A030`); `render` reads it and decides what the arguments mean (which texels, which blend, how the grid's lines are drawn).
//
// Read by `render::buildTitleDraw` (docs/behaviour/render-title.md); every change bumps `kTitleFrameVersion`.
//
// Units. Screen positions are the original's 640 x 448 screen in pixels (the chip's field of 224 lines is two of these, and its x, y words are sixteenths of a field pixel about the offset (1728, 1936):
// `ui::TitleScreen` converts them). Alphas are the game's bytes: 0x80 is 1.0 (the chip's scale). The picture is 4:3 on black behind it.
//
// What the game draws on a tick of the running title (docs/behaviour/title-screen.md 4.2), in its order, when `sceneDrawn`: the colour fill `0x21E968(0, 0, 0, clearAlpha)`; the letterbox bars
// (`0x249E48`, constants of the game's code: `kTitleBars`); the grid's three draws `0x249A30(.., gridPhase)` (the grid's picture, slid by `gridShift`), `0x2496B0(.., gridPhase, gridScroll)`, `0x249D10(.., gridPhase, gridScroll, 0x1C40)` (their
// geometry is the render's); the sprites (`0x2494C8`); and, in a tick that calls the fade (`0x259E30`), its full-screen black quad of `fadeAlpha`. Before `sceneDrawn` only the fill is drawn.
#include <array>
#include <cstdint>
#include <vector>

namespace kamata::view {

// Version 2: `gridShift` (the grid picture's slide; version 1 called it an alpha).
inline constexpr std::uint32_t kTitleFrameVersion = 2;

inline constexpr int kTitleSprites = 4;   // the logo, the namco mark, the copyright line, PRESS START (the game's order in `0x2494C8`)

enum class TitlePhase : std::uint8_t {
  Loading,   // state 0 of `0x24EBB8`: the title's sound bank loads; nothing is drawn (the previous screen's last picture was black)
  Running,   // state 1: the title; the frame says nothing more of it: the leaving fade is `fading`
};

enum class TitleExit : std::uint8_t {
  None,      // the title goes on
  Menus,     // Start: the fade is done and the handler word becomes 0x50000
  Demo,      // the time-out with the demo's turn (the game's toggle word is 0): the demo race's load follows (state 3)
  Attract,   // the time-out with the attract script's turn (the toggle is 1): the attract script follows (state 2)
};

enum class TitleSound : std::uint8_t {
  Release,        // `0x29A0C0`: the title's sound bank (0x38D) and the cue 0xEB3 are released
  StartCue,       // `0x2A0440(2, 0xFFFF, 3)`: the cue of the first tick of the leaving fade after Start
  CounterCue,     // `0x2A0440(0x61, 0xFFFF, 3)`: at the title's 200th tick
};
// The arguments of the title's calls above (the cues' sound, volume and ramp).
inline constexpr std::int32_t kTitleStartCueSound = 2, kTitleCounterCueSound = 0x61, kTitleCueVolume = 0xFFFF, kTitleCueRamp = 3;

// A sprite of `0x2494C8` while it is drawn: its index in the game's table and its alpha (of 0x80), the colour's other channels being 0x80 (unmodulated).
// Its place is the game's table entry (`0x32A700`) read as the chip's words: `source` is the texture word, which names the image the title loaded (the render's to resolve), the texels are the
// corners of the part of that image (0.5 texel units kept as floats) and the corners are in screen pixels of the 640 x 448 picture, the chip's offset (1728, 1936) removed and its field's lines doubled.
struct TitleSprite {
  std::uint8_t index = 0;
  std::uint8_t alpha = 0;
  std::uint64_t source = 0;
  float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
  float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
};

// The letterbox bars (`0x249E48`), in the 448-line screen: black at alpha 0x80 from the screen's edge to `solid`, fading to alpha 0 at `edge` (the top bar's `solid` is below its edge line 0, the bottom's
// above line 448).
struct TitleBar {
  float solidLine = 0.0f;   // the line at which the full alpha ends (top bar) or begins (bottom bar)
  float edgeLine = 0.0f;    // the line at which the alpha has fallen to 0
};
inline constexpr std::array<TitleBar, 2> kTitleBars{{{46.0f, 58.0f}, {406.0f, 394.0f}}};

struct TitleFrame {
  TitlePhase phase = TitlePhase::Loading;
  std::uint32_t tick = 0;        // the screen's own tick: calls of `TitleScreen::step` since the screen was made (0 on the first)
  std::uint32_t counter = 0;     // the game's counter (`0x1E3081C`) after the tick's increment; 0 before the running state
  bool drawn = false;            // the picture function ran this tick (the running state): false while loading
  bool sceneDrawn = false;       // the counter has passed 30: the grid, the bars and the sprites are drawn
  std::uint8_t clearAlpha = 0;   // the colour fill's alpha: 0x80 before the scene, then falling to 0 over 180 ticks (`0x80 - t * 0x80 / 180`, t = counter - 30)
  std::uint16_t gridPhase = 0;   // (counter + 0x21C) mod 0x708
  std::int32_t gridScroll = 0;   // 0x3200 - gridPhase * 0x2580 / 900: the grid's slide, in the chip's sixteenths
  std::uint8_t gridShift = 0;    // the slide of the grid's picture across its small target (`0x249A30`'s texture coordinate), in sixteenths of a texel: ~(gridPhase * 0xC0 / 0x1E) & 0xFF
  std::vector<TitleSprite> sprites;   // the sprites drawn, in the game's order
  bool fading = false;           // the leaving fade (`0x259E30`) ran this tick
  std::uint8_t fadeAlpha = 0;    // its black quad's alpha: 4 a tick up to 0x80
  std::vector<TitleSound> sounds;
  TitleExit exit = TitleExit::None;   // how the title ended in this tick, None while it goes on
  bool done() const { return exit != TitleExit::None; }   // the title has finished: the flow goes on (`exit` says where)
};

}  // namespace kamata::view
