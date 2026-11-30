#include "ui/menu/screens/replay_offer/replay_offer.h"

#include <cassert>

#include "core/race_mode.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

using core::RaceMode;

namespace race = kit::ext::race;
namespace u1b = kit::ext::u1b;
using namespace replay_offer;

namespace {

// ---- The game's numbers -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The helpers the oracle logs (a `helpers` line of the walk's rows): the draw state `0x258220` and the panel `0x25B028`, which write their GS packets inline.
constexpr std::uint32_t kHelperDrawState = 0x258220, kHelperPanel = 0x25B028;
constexpr std::uint32_t kPanelRow = 4;   // the row of the race-side sprite table the panel draws (the camera line's box)

// The texts (the executable's): the lap line's ("LAP", "\7%2d\7" with the narrow digits, "LAP        /", "%d", "%2d"), the exit line, the rank, the camera line ("[", "CAMERA : ", "%s", "]") and the camera's four
// names, which the game copies onto its stack as a table of 16-byte entries (Normal, Race Analysis, Driver's View, Car View).
constexpr std::uint32_t kTextLap = 0x333E48, kFormatLapNarrow = 0x333E50, kTextLapOf = 0x32C090, kFormatNumber = 0x333E58, kFormatTwoDigits = 0x333E60;
constexpr std::uint32_t kTextExit = 0x32C0A0, kTextRank = 0x333E68;
constexpr std::uint32_t kTextOpen = 0x333E70, kTextCamera = 0x32C0F8, kFormatString = 0x333DB0, kTextClose = 0x333E78;
constexpr std::uint32_t kViewNames = 0x32C0B8, kViewNameStride = 0x10, kViewCount = 4;

// The colour table's entries: the texts' white (0xEB), the lap's own (0xE8), the rank's (0x92).
constexpr int kColourText = 0xEB, kColourLap = 0xE8, kColourRank = 0x92;
// The fonts: the lap line's (0xE), the exit line's (0x11), the camera line's (0x12) and the rank's (0x13; the camera's name is measured with it too, a quirk of the game kept as it is).
constexpr int kFontLap = 0xE, kFontExit = 0x11, kFontCamera = 0x12, kFontRank = 0x13;

// The bars: two fills of 0x280 by 0x30 at the top and the bottom of the 0x1C0 rows, each edged by a white line (y 0x30 and 0x18E), drawn in a translucent black. While the counter is below `kCounterSlide` each is
// 2 * counter rows high and its line follows its edge.
constexpr int kScreenWidth = 0x280, kScreenHeight = 0x1C0, kBarHeight = 0x30, kLowerLine = 0x18E, kLowerLineSlide = 0x1BE;
constexpr std::uint32_t kLineColour = 0x80808080u, kLineTint = 0xFFFFFF, kBarColour = 0x4D000000u, kBarTint = 0xFFFFFF;
constexpr std::uint32_t kPanelWhite = 0x80808080u, kPanelSlideBytes = 0x808080u, kPanelSlideAlphaStep = 0x5000000u;
// The two rectangles the function keeps on its stack for the fills (`sp` and `sp + 0x10` of the reference machine's frame, which the trace shows).
constexpr std::uint32_t kStackRect = 0x1FFFE30, kStackRectLower = kStackRect + 0x10;

// The common file's packets the texts' batches are sent with (`0x21F980`): packet 6 (the bars and the panel), 1 (the lap line), 3 (the camera line).
constexpr std::uint32_t kSendBars = race::kSendPacket0 + 4 * 6, kSendLap = race::kSendPacket0 + 4 * 1, kSendCamera = race::kSendPacket0 + 4 * 3;
// The tail packet the function writes itself before its kick (`0x21FCE8` from 0x25FFB4): GIF tag 0x8004 and the registers it sets back.
constexpr std::uint32_t kTailPacket = 0x8004;

constexpr std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
constexpr int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// The lap the line shows (`0x25FA90` to `0x25FB18`): the shown car's lap word, at least 1 and at most the race's laps. The two-player race shows the car of the player `player` names.
int shownLap(const RaceFacts& race, int mode) {
  int lap = asInt(race.lapRecordCount);
  if (mode == core::word(RaceMode::TwoPlayers)) lap = asInt(race.player == 0 ? race.altRecordCount : race.secondRecordCount);
  if (lap == 0) return 1;
  return asInt(race.lapCount) < lap ? asInt(race.lapCount) : lap;
}

// The lap line (`0x25FB1C` to `0x25FC54`). The 99 trial: "LAP" and the lap in the narrow digits, right-aligned at 0x240. The others: "LAP        /", the lap right-aligned at 0x240 and the race's laps after it.
void lapLine(MenuKit& kit, int mode, int lap) {
  view::MenuCallFrame& frame = kit.context().frame;
  if (mode == core::word(RaceMode::NinetyNineTrial)) {
    kit.text(0x25FB5C, kFontLap, 0x1DE, 0x1E, exeText(kTextLap), kit.colour(0x25FB40, kColourText));
    const std::uint32_t number = u1b::bufferText(frame, kFormatLapNarrow, {u1b::FormatArg::number(lap)});
    const int width = kit.textWidth(0x25FB7C, kFontLap, number);
    const std::uint32_t colour = kit.colour(0x25FB8C, kColourLap);
    kit.text(0x25FBA4, kFontLap, 0x240 - width, 0x1E, number, colour);
    return;
  }
  kit.text(0x25FBDC, kFontLap, 0x1D8, 0x1E, exeText(kTextLapOf), kit.colour(0x25FBC0, kColourText));
  const std::uint32_t number = u1b::bufferText(frame, kFormatNumber, {u1b::FormatArg::number(lap)});
  const int width = kit.textWidth(0x25FBFC, kFontLap, number);
  const std::uint32_t colour = kit.colour(0x25FC0C, kColourLap);
  kit.text(0x25FC24, kFontLap, 0x240 - width, 0x1E, number, colour);
  const std::uint32_t laps = u1b::bufferText(frame, kFormatTwoDigits, {u1b::FormatArg::number(asInt(kit.state().race.lapCount))});
  kit.text(0x25FC58, kFontLap, 0x252, 0x1E, laps, kit.colour(0x25FC40, kColourText));
}

// The rank (`0x25FCCC` to `0x25FD70`): "RANK" and the first player's place plus one, right-aligned at 0x1CC.
void rankLine(MenuKit& kit) {
  kit.text(0x25FD1C, kFontRank, 0x175, 0x21, exeText(kTextRank), kit.colour(0x25FD04, kColourRank));
  const std::uint32_t place = u1b::bufferText(kit.context().frame, kFormatTwoDigits, {u1b::FormatArg::number(asInt(kit.state().race.playerRank) + 1)});
  const int width = kit.textWidth(0x25FD48, kFontRank, place);
  const std::uint32_t colour = kit.colour(0x25FD58, kColourRank);
  kit.text(0x25FD70, kFontRank, 0x1CC - width, 0x21, place, colour);
}

// The camera line (`0x25FD70` to `0x25FEE4`): "[", "CAMERA : ", the view's name centred on 0xBA (measured in the rank's font, drawn in the camera line's), "]".
void cameraLine(MenuKit& kit) {
  view::MenuCallFrame& frame = kit.context().frame;
  // The view is 0 to 3 (the replay camera steps it round: `DemoCameraState::mode`); the game's table holds those four names and nothing after them, so a view past it is the caller's error, never a read past
  // the table (a release build shows the last name).
  const std::uint32_t lent = kit.state().race.replayView;
  assert(lent < kViewCount && "the replay camera's view is 0 to 3");
  const std::uint32_t view = lent < kViewCount ? lent : kViewCount - 1;
  kit.text(0x25FE34, kFontCamera, 0x12, 0x1A0, exeText(kTextOpen), kit.colour(0x25FE1C, kColourText));
  const std::uint32_t label = u1b::bufferText(frame, kTextCamera);
  kit.text(0x25FE64, kFontCamera, 0x1B, 0x1A1, label, kit.colour(0x25FE4C, kColourText));
  const std::uint32_t name = u1b::bufferText(frame, kFormatString, {u1b::FormatArg::text(stackCopyOfExeText(kViewNames + view * kViewNameStride))});
  const int width = kit.textWidth(0x25FE88, kFontRank, name);
  const std::uint32_t colour = kit.colour(0x25FEA4, kColourText);
  kit.text(0x25FEBC, kFontCamera, 0xBA - width / 2, 0x1A1, name, colour);
  kit.text(0x25FEE4, kFontCamera, 0xF2, 0x1A0, exeText(kTextClose), kit.colour(0x25FECC, kColourText));
}

}  // namespace

void replay_offer::resetCounter(MenuState& state, std::size_t row) { state.screen[row][kCounter] = 0; }

MenuResult stepReplayOffer(MenuKit& kit, std::size_t row) {
  std::uint32_t& counter = kit.state().screen[row][kCounter];
  const int n = asInt(counter);
  const RaceFacts& facts = kit.state().race;
  const int mode = asInt(kit.state().outside[outside_word::kRaceMode]);

  race::helper(kit, 0x25F8B8, kHelperDrawState, {0, 0, 1, 1, 0, 0, 0});
  kit.drawState(0x25F8DC, {1, 6, 0x40, 1, 0, 0, 1, 2});
  int barHeight = kBarHeight, lowerTop = kScreenHeight - kBarHeight;
  if (n < asInt(kCounterSlide)) {
    // The slide: the panel grows (its scale counter / 24, its alpha 5 * counter) and the bars' edges move in by two rows a tick.
    race::helper(kit, 0x25F92C, kHelperPanel, {kPanelRow, asWord(n) * kPanelSlideAlphaStep | kPanelSlideBytes}, {static_cast<float>(n) / 24.0f});
    race::send(kit, 0x25F944, kSendBars);
    gradientLine(kit, 0x25F97C, 0, n * 2, kScreenWidth, n * 2, kLineColour, kLineColour, kLineTint);
    gradientLine(kit, 0x25F9B4, 0, kLowerLineSlide - n * 2, kScreenWidth, kLowerLineSlide - n * 2, kLineColour, kLineColour, kLineTint);
    barHeight = n * 2;
    lowerTop = kScreenHeight - n * 2;
  } else {
    race::helper(kit, 0x25FA04, kHelperPanel, {kPanelRow, kPanelWhite}, {1.0f});
    race::send(kit, 0x25FA30, kSendBars);
    gradientLine(kit, 0x25FA64, 0, kBarHeight, kScreenWidth, kBarHeight, kLineColour, kLineColour, kLineTint);
    gradientLine(kit, 0x25FA90, 0, kLowerLine, kScreenWidth, kLowerLine, kLineColour, kLineColour, kLineTint);
    lapLine(kit, mode, shownLap(facts, mode));
    race::send(kit, 0x25FC78, kSendLap);
    // "START BUTTON : EXIT", cut to a letter every two ticks after the slide (the game's `buffer[(counter - 0x18) / 2] = 0`, a byte store).
    const std::uint32_t exitText = cutText(kit.context().frame, u1b::bufferText(kit.context().frame, kTextExit), static_cast<std::uint8_t>((n - asInt(kCounterSlide)) / 2));
    kit.text(0x25FCCC, kFontExit, 0x10, 0x20, exitText, kit.colour(0x25FCB4, kColourText));
    // The rank: the Grand Prix and the Duel (the game's unsigned `mode < 2`), the 99 trial and mode 5.
    if (static_cast<std::uint32_t>(mode) < 2u || mode == core::word(RaceMode::NinetyNineTrial) || mode == core::word(RaceMode::PacMan)) rankLine(kit);
    cameraLine(kit);
    race::send(kit, 0x25FEFC, kSendCamera);
  }
  kit.fill(0x25FF1C, kStackRect, 0, 0, kScreenWidth, barHeight, kBarColour, kBarTint, 1);
  kit.fill(0x25FF34, kStackRectLower, 0, lowerTop, kScreenWidth, barHeight, kBarColour, kBarTint, 1);
  kit.directPacket(0x25FFB4, kTailPacket, {});   // the tail packet and its kick (the end of the oracle's scope)
  counter = asWord(n + (n < asInt(kCounterLast) ? 1 : 0));
  return {};
}

}  // namespace kamata::ui::menu
