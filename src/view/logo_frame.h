#pragma once
// The Namco logo's picture of one tick, as plain data (docs/behaviour/logo-screen.md 7; D484): what the logo screen (`ui/logo_screen`) hands to the renderer, which turns it into passes.
// Neither side includes the other: `ui` fills it from the game's logo script, `render` reads it, both include this and `core`. It holds the arguments of the game's own draw calls for the
// tick (the addresses are the game's, read in Fukami's generated code), never a graphics type and never a pointer.
//
// PROVISIONAL (assumed shape until the renderer's logo pass uses it; every change bumps `kLogoFrameVersion`).
//
// Units. Every position is in the 640 x 448 screen of the original, in pixels (a float: the game's sixteenths of a pixel, and of a field line, are exact in it; a field line is two of
// these 448 lines). The picture is 4:3 and black behind it; the renderer places it (docs/behaviour/logo-screen.md 7). Colours are the game's bytes: 0x80 is 1.0 in the alpha and in the
// modulation (the chip's scale), so an alpha of 128 is opaque and 2 is one sixty-fourth.
//
// Order of draws in the game, which the renderer keeps (docs/behaviour/logo-screen.md 7.2):
//   build-up (`phase == BuildUp`):  streaks (0x2B7F90); for each part 0 to 4 in order, either its model (the car builder 0x222EB8, lit, grey) or its sprites; the black cover; the glow (0x2B8F98);
//                                   then, from the tick 130 of the build-up on, the "PRODUCED BY" sprite (0x2B6B98), its alpha rising to 128 over ten ticks.
//   settled, fade-out:              the dots (0x2B83D0), then the "PRODUCED BY" sprite (0x2B6B98).  (At the one tick the fade-out starts the game draws the sprite first: no overlap, no effect.)
#include <array>
#include <cstdint>
#include <vector>

namespace kamata::view {

inline constexpr std::uint32_t kLogoFrameVersion = 2;   // 2: the tick's sound calls (`sounds`, playtest 1.3)

inline constexpr int kLogoParts = 5;         // the letters n a m c o: the model's five parts, and the sprites of the atlas (pieces 0 to 4 sharp, 5 to 9 blurred)
inline constexpr int kLogoGroups = 6;        // the dots' groups by x (assets::LogoPoint::group)
inline constexpr int kLogoPartSprites = 3;   // a finished part draws its sharp piece twice and its blurred piece once
inline constexpr std::uint32_t kLogoColourBase = 0x00808080u;   // blue, green, red at the scale's 0x80 (1.0); a colour word's top byte is the alpha
inline constexpr std::uint32_t kLogoFullColour = 0x80808080u;    // the same at the full alpha: the unmodulated, opaque colour
inline constexpr std::uint8_t kLogoProducedPiece = 10;   // the atlas piece of "PRODUCED BY" (assets::LogoFile image chain 3, the eleventh piece)

enum class LogoPhase : std::uint8_t {
  Waiting,    // before the set-up: nothing is drawn (the load and the wait of states 0 and 1 of the script)
  BuildUp,    // the script's state 6: the model's parts come in, the dots stream out of the anchor; 141 ticks (the game's ticks 32 to 172)
  Settled,    // state 3: the dots are still and "PRODUCED BY" is on; 1 + 121 ticks (173 to 294)
  FadeOut,    // state 4: the same, fading to black; 1 + 61 ticks (295 to 356)
  Ending,     // state 2: nothing is drawn; `done` becomes true on the last of its three ticks (357 to 359), when the next phase's load is ready
};

// One call of the game's sprite routine `0x2B6B98(piece, x, y, colour, mode)`: an atlas piece at a screen position (its top left) with a colour word (alpha in the top byte, then blue,
// green, red: 0x80808080 is the full-alpha, unmodulated one). `mode` is the routine's last argument (0, 1 or 3): its two low bits choose the blend and the texture filter (the routine's
// to read: docs/behaviour/logo-screen.md 7.3).
struct LogoSprite {
  std::uint8_t piece = 0;
  std::int16_t x = 0, y = 0;
  std::uint32_t colour = kLogoFullColour;
  std::uint8_t mode = 0;
};

// A part of the model (a letter) while it comes in. `model` is true until the part is finished (the game draws the model's part `i` then and no sprite); after that its sprites are drawn.
// The pose is the game's: the part is turned about the x axis by `rotationX` radians (a stage of the model's rotation: the game builds the matrix with the library routine `0x2CA7C0` from the
// vector (rotationX, 0, 0)) and moved by (0, `translationY`, `translationZ`); the camera is the logo's own (`0x2B8820`, docs/behaviour/logo-screen.md 7.4).
struct LogoPart {
  bool model = false;
  float rotationX = 0.0f;
  float translationY = 0.0f, translationZ = 0.0f;
  std::array<LogoSprite, kLogoPartSprites> sprites{};
  std::uint8_t spriteCount = 0;
};

// A dot of the settled and fading picture: a point of colour (red, 0, 0) at (x, y).
struct LogoDotPoint {
  float x = 0.0f, y = 0.0f;
  std::uint8_t red = 0;
};

// A dot's streak while the build-up runs (`0x2B7F90`): three thin triangles with their apex at (x1, y1) and their base a vertical bar on x = x2 about y2 (the three bars of
// `kLogoStreakBars`, in sixteenths of a field line, so a bar is `y2 + offset / 8` screen lines), additive, colour (red, 0, 0) and the alpha of its group (`LogoFrame::streakAlpha`).
// (x1, y1) and (x2, y2) are the dot and the dot scaled about the anchor, truncated to the chip's sixteenths as the game does, then in screen pixels.
struct LogoStreak {
  float x1 = 0.0f, y1 = 0.0f, x2 = 0.0f, y2 = 0.0f;
  std::uint8_t red = 0;
  std::uint8_t group = 0;
};

struct LogoStreakBar {
  std::int8_t top, bottom;   // sixteenths of a field line from y2
};
inline constexpr std::array<LogoStreakBar, 3> kLogoStreakBars{{{-24, 8}, {-8, 24}, {-16, 16}}};

// The logo's sound calls in a tick (playtest 1.3; docs/behaviour/logo-screen.md): the install step `0x2B7870` runs `0x2B78D0`, which waits for the bank 0x3A3's load (`0x2B65D0`: `0x2A00D8(0x3A3, 1, 0)`
// until done) and starts the jingle's voice pair (`0x2B65F8`: `0x2A0460(0x62, 0x63, 0xFFFF, 0xFFFF, 0)`); state 2's first step `0x2B7650` stops the pair and releases the bank (`0x2B6618`: `0x2A0558`,
// `0x2A0368(0x3A3)`).
enum class LogoSound : std::uint8_t {
  Jingle,    // the bank comes in and the pair starts
  Release,   // the pair stops and the bank goes
};
inline constexpr std::int32_t kLogoJingleFirst = 0x62, kLogoJingleSecond = 0x63, kLogoJingleVolume = 0xFFFF, kLogoJingleRamp = 0;

struct LogoFrame {
  LogoPhase phase = LogoPhase::Waiting;
  std::uint32_t tick = 0;   // the screen's own tick: calls of `LogoScreen::step` since the screen was made (0 on the first)
  bool loadNext = false;    // from the set-up tick on: the game's handler runs the next phase's background load (`0x23DC98`) every tick until it reports done
  bool done = false;        // the screen has finished: the flow may go on to the next screen (the game sets its mode request `0x60001` then)
  std::vector<LogoSound> sounds;   // the tick's sound calls, in order

  // Build-up.
  std::array<LogoPart, kLogoParts> parts{};
  std::vector<LogoStreak> streaks;                    // only for the dots of a group that has started
  std::array<std::uint8_t, kLogoGroups> streakAlpha{};   // 0, 1 or 2 (of 128) per group: the timer's last two ticks
  std::uint8_t cover = 0;      // alpha (of 128) of a black rectangle over the whole picture: 128 on the first tick and 0 from the twenty-first (the game draws it for the first 20 ticks)
  bool glow = false;           // the nine feedback sprites of `0x2B8F98` are drawn: the previous picture at the offsets (-1..1, -1..1) screen pixels of a 640 x 224 field, alpha `glowAlpha` / 128
  std::uint8_t glowAlpha = 0;  // 0 to 32: a quarter of the fifth part's fade value

  // Dots (settled and fade-out) and "PRODUCED BY" (from late in the build-up on).
  std::vector<LogoDotPoint> dots;
  std::uint8_t dotFog = 0;     // 255 while settled, then down to 0: the dots' fog coefficient (the game's `w`), a fade to black
  bool produced = false;       // "PRODUCED BY" is drawn (from the build-up's tick 130 on: its alpha is in `producedSprite.colour`)
  LogoSprite producedSprite{};
};

}  // namespace kamata::view
