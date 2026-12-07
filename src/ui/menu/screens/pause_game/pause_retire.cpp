// The pause's retire: the confirmation's fade (state 2), the results of a retire, the RETRY / QUIT GP page (state 3) and the leave (state 4).
#include "ui/menu/screens/pause_game/pause_game_parts.h"

namespace kamata::ui::menu::pause_game {

namespace {

// A fade of one colour entry by a gauge: save, fade by the byte of 127 minus the gauge (or the gauge itself), the caller draws, restore.
std::uint32_t byteOf(int v) { return asWord(v) & 0xFF; }

constexpr std::uint32_t kHelperRetireResult = 0x29A370;   // the result helper a retire's end calls
constexpr int kRetireFadeEnd = 0xB5;                      // the counter from which a retire that still works ends with result 9

void retireTimeout(Pause& p) {
  if (p.count() >= kRetireFadeEnd && p.result == 1) p.result = 9;
}

}  // namespace

// 0x25CCC0, state 2 (the modes other than 3 and 6): the retire confirmation's fade: the list fades out, the page's rules and the dim close in. 160 ticks, then state 3.
void stateRetireFade(Pause& p) {
  MenuKit& kit = p.kit;
  const int c = p.count();
  kit.colourSave(0x25DCE8, 0, 0xEB);
  kit.colourFade(0x25DD10, 0xEB, asInt(byteOf(f2i(kit.gauge(0x25DCF8, c, 0x1E, 0x7F)))));
  p.timer() += 1;
  p.w[kPointerX] = 0xF4;
  const int target = p.cur() * p.spacing + 0xB0;
  const int py = asInt(p.w[kPointerY]);
  if (py < target) p.w[kPointerY] = asWord(py + 2);
  else if (target < py) p.w[kPointerY] = asWord(py - 2);
  const int x = asInt(p.w[kPointerX]), y = asInt(p.w[kPointerY]);
  race::helper(kit, 0x25DD88, kHelperSprite, {0x20, 0xEC, asWord(y - 8), kit.colour(0x25DD70, 0xEB)});
  const float dotRate = kit.exeReal(0x333478);
  const float angle = static_cast<float>(c * -6 + 0xB4);
  const int dx = f2i(core::gameCos(wrapAngle(angle) * dotRate) * 16.0f);
  const int dy = f2i(core::gameSin(wrapAngle(angle) * dotRate) * 8.0f);
  race::helper(kit, 0x25DE34, kHelperSprite, {0x21, asWord(x + dx - 4), asWord(y + dy - 4), kit.colour(0x25DE20, 0xEB)});
  race::helper(kit, 0x25DEB4, kHelperSprite, {0x21, asWord(x - dx - 4), asWord(y - dy - 4), kit.colour(0x25DEA0, 0xEB)});
  kit.colourRestore(0x25DEC0, 0, 0xEB);
  race::helper(kit, 0x25DEC8, kHelperLayer, {4});

  kit.colourSave(0x25DED4, 0, 0xEB);
  kit.colourFade(0x25DF00, 0xEB, asInt(byteOf(f2i(127.0f - kit.gauge(0x25DEE8, c - 0x3C, 0x28, 0x7F)))));
  const std::uint32_t result = exeText(0x333E20);
  const int width = kit.textWidth(0x25DF14, 5, result);
  kit.text(0x25DF48, 0x11, 0x140 - width / 2, 0xA8, result, kit.colour(0x25DF30, 0xEB));
  kit.colourRestore(0x25DF54, 0, 0xEB);

  kit.colourSave(0x25DF84, 0, 0xE3);
  kit.colourFade(0x25DFB0, 0xE3, asInt(byteOf(f2i(127.0f - kit.gauge(0x25DF98, c - 0x50, 0x3C, 0x7F)))));
  const int lineEnd = f2i(kit.gauge(0x25DFC4, c - 0x3C, 100, 400));
  const std::uint32_t a = kit.colour(0x25DFD8, 0xE3), b = kit.colour(0x25DFE4, 0xE3);
  gradientLine(kit, 0x25E008, 0x78, 0xCA, lineEnd + 0x78, 0xCA, a, b, 0xFFFFFF);
  kit.colourRestore(0x25E014, 0, 0xE3);

  const int bars = f2i(kit.gauge(0x25E024, c, 0x3C, 0x80));
  const int topHeight = f2i(kit.gauge(0x25E04C, c, 0x78, 0xA4));
  kit.fill(0x25E070, kStackRect, 0, 0, 0x280, topHeight, asWord(bars << 24), 0xFFFFFF, 0);
  const int lowHeight = f2i(kit.gauge(0x25E08C, c, 0x78, -0xA4));
  kit.fill(0x25E0B0, kStackRect, 0, 0x1C0, 0x280, lowHeight, asWord(bars << 24), 0xFFFFFF, 0);
  const int wash = f2i(kit.gauge(0x25E0D0, c, 0xB4, 0x80)), wash2 = f2i(kit.gauge(0x25E0E4, c, 0xB4, 0x20));
  kit.fill(0x25E118, kStackRect, 0, 0, 0x280, 0x1C0, asWord(wash * 0x1000000 + wash2 * 0x10000), 0xFFFFFF, 1);
  if (c < 0xA0) {
    const float f = kit.gauge(0x25E13C, c - 0x23, 0x7D, 0x50);
    race::helper(kit, 0x25E174, kHelperRing, {0xFFFFFE98u, asWord(f2i((1.0f - f / 100.0f) * 116.0f)), 4});
    kit.colour(0x260040, 0xEB);
    const int ringAlpha = f2i(kit.gauge(0x25E184, c, 0x14, 0x3F));
    race::helper(kit, 0x25E1A4, kHelperAlpha, {0, 1, 2, 1, asWord(ringAlpha + 0xC0)});
    const float f2 = kit.gauge(0x25E1B8, c - 0x23, 0x7D, 0x50);
    const int panelAlpha = f2i(kit.gauge(0x25E1D8, c, 0x14, 0x40));
    race::helper(kit, 0x25E204, kHelperPanel, {0, asWord(panelAlpha * 0x1010101 + 0x40404040)}, {1.0f - f2 / 100.0f});
  }
  const float dim = kit.gauge(0x25E240, c, 0x3C, 0x40);
  const float dim2 = kit.gauge(0x25E254, c, 0x3C, 0x20);
  kit.fill(0x25E290, kStackRect, 0, 0, 0x280, 0x1C0, asWord(f2i(dim + 64.0f) * 0x1000000 + f2i(dim2) * 0x10000), 0xFFFFFF, 1);
  if (c == 0xA0) {
    p.cursor() = 0;
    p.timer() = 0x1E;
    p.counter() = 0;
    race::helper(kit, 0x25E2B4, 0x2C2B58, {});   // 0x2C2B58: the lap list's animation starts (entry 5: 0x2B6678 then 0x2B6720)
    race::animationStart(kit, 0x2C2B78, 5, p.anim, 0, 0, 900, 1);
    race::animationRestart(kit, 0x25E2B4, 5, p.anim);
    p.state() += 1;
  }
  p.counter() += 1;
  retireTimeout(p);
}

namespace {

// The end of a retire's results handler (state 2 and state 3): its result (an Exit's code; 1 while it works). Any other value ends the retire: the state goes back to 0 and the result helper 0x29A370 runs.
void endRetireWith(Pause& p, const MenuResult& handled, std::uint32_t site) {
  p.result = handled.kind == MenuResultKind::Exit ? asInt(handled.code) : 1;
  if (p.result != 1) {
    p.state() = kStateOpening;
    race::helper(p.kit, site, kHelperRetireResult, {});
  }
}

}  // namespace

// 0x25CCC0, state 2 for the modes 3 and 6: no fade of its own, the mode's results handler (0x270910, 0x273C98) runs in its place, the counter climbing by 4 a tick. An unported handler is passed on.
MenuResult stateRetireResults(Pause& p) {
  const MenuResult handled = stepResultsOfMode(p.kit, p.row, asWord(p.mode));
  if (handled.kind == MenuResultKind::Unported) return handled;
  endRetireWith(p, handled, 0x25DCD4);
  p.counter() += 4;
  retireTimeout(p);
  return MenuResult{};
}

namespace {

// ---- State 3 (the RETRY / QUIT GP page) and state 4 (the leave): walk W8's ticks 4911 to 5600 ---------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kHelperBox = 0x252CC0;
constexpr std::uint32_t kRetireDelay = 1000, kRetireDecision = 0x424;   // the page takes input until counter 1000; the decision acts at counter 0x424
constexpr std::uint32_t kLeaveWords = 18;   // the stack table of the 3D arrows at the page's lower right (`0x32BF10`, 16 words, two more the frame holds)

// The chances left, as the page reads it (-1: the Grand Prix is over).
int chancesLeft(Pause& p) { return static_cast<std::int16_t>(p.chancesWord()); }

// The line of the table of class names (0x305558) the page shows for the mode: the Grand Prix's class, the duel's opponent after six lines, the Time Attack's class after eleven, then one line a mode.
int retireClassLine(Pause& p) {
  const auto half = [&](std::uint32_t address) { return static_cast<std::int16_t>(kit::ext::runner::prefixHalf(p.kit, address)); };
  switch (core::raceModeOfWord(p.mode).value_or(RaceMode::GrandPrix)) {
    case RaceMode::Duel: return half(0x1E2D14A) + 6;
    case RaceMode::TimeAttack: return half(0x1E2D14C) + 0xB;
    case RaceMode::FreeRun: return 0xE;
    case RaceMode::NinetyNineTrial: return 0xF;
    case RaceMode::PacMan: return 0x10;
    case RaceMode::TwoPlayers: return 0x11;
    case RaceMode::GrandPrix:
    case RaceMode::Demo: break;
  }
  return half(0x1E2D14A);   // the Grand Prix's class (the game's default for the mode words it does not list)
}

// Whether the retire's page waits for the decision (counter past 1000: it reaches 0x424, or the leaving fade (0x259E30) ends).
bool retireDecides(Pause& p) {
  if (p.count() <= static_cast<int>(kRetireDelay)) return false;
  if (p.count() == static_cast<int>(kRetireDecision)) return true;
  return p.kit.fadeOutStep(0x25E324);
}

}  // namespace

// 0x25CCC0, state 3 for the modes other than the Grand Prix, before the page draws: at the decision the mode's results handler runs (0x26D890, 0x26F6E0, 0x271BE8, 0x2730A8, 0x273C98 for modes 1, 2, 4, 5, 6);
// the counter is set to 0x424 and a result other than 1 ends the retire. The Free Run has no case in that switch (its results run in state 2, which never goes on to state 3: the state moves on only in the else-branch of
// state 2, which the modes 3 and 6 skip), so on this path the answer stays 1: the decision is made, the counter set, nothing ends. Not reachable (no walk); written as the code reads. An unported handler is passed on.
MenuResult retireResultsHandler(Pause& p) {
  if (!retireDecides(p)) return MenuResult{};
  if (p.is(RaceMode::FreeRun)) {
    p.counter() = kRetireDecision;
    return MenuResult{};
  }
  const MenuResult handled = stepResultsOfMode(p.kit, p.row, asWord(p.mode));
  if (handled.kind == MenuResultKind::Unported) return handled;
  endRetireWith(p, handled, 0x25E3C0);
  p.counter() = kRetireDecision;
  return MenuResult{};
}

namespace {

// The retire page's result line and the rule under it.
void drawRetireTitle(Pause& p, int c) {
  MenuKit& kit = p.kit;
  const std::uint32_t resultText = exeText(0x333E20);
  const int resultWidth = kit.textWidth(0x25E3D4, 5, resultText);
  kit.colourSave(0x25E3F4, 0, 0xEB);
  kit.colourFade(0x25E420, 0xEB, asInt(byteOf(f2i(kit.gauge(0x25E408, c - 1000, 0x3C, 0x7F)))));
  const std::uint32_t resultColour = kit.colour(0x25E428, 0xEB);
  kit.text(0x25E440, 0x11, 0x140 - resultWidth / 2, 0xA8, resultText, resultColour);
  kit.colourRestore(0x25E44C, 0, 0xEB);
  kit.colourSave(0x25E458, 0, 0xE3);
  kit.colourFade(0x25E484, 0xE3, asInt(byteOf(f2i(kit.gauge(0x25E46C, c - 1000, 0x3C, 0x7F)))));
  {
    const std::uint32_t a = kit.colour(0x25E48C, 0xE3), b = kit.colour(0x25E498, 0xE3);
    gradientLine(kit, 0x25E4BC, 0x78, 0xCA, 0x208, 0xCA, a, b, 0xFFFFFF);
  }
  kit.colourRestore(0x25E4C8, 0, 0xE3);
}

// The class line in its box, and the race's lap times.
void drawRetireClassAndLaps(Pause& p, int c) {
  MenuKit& kit = p.kit;
  const int classLine = retireClassLine(p);
  kit.colourSave(0x25E570, 0, 0xEB);
  kit.colourFade(0x25E5BC, 0xEB, asInt(byteOf(f2i(127.0f - kit.gaugeEased(0x25E598, c, 0x3C, 1000, kRetireDecision, 0x7F)))));
  const std::uint32_t boxColour = kit.colour(0x25E5C4, 0xEB);
  race::helper(kit, 0x25E5E0, kHelperBox, {0x10F, 0x78, 0xAE, 0, 0, boxColour}).extra[0] = race::titlePlate(kit) + 1;   // the box behind the class line: it writes its packet inline and is not logged (site: its kick's);
                                                                                                                       // K8 R7: `extra[0]` the race's title plate + 1, which the box shows
  race::send(kit, 0x25E5F8, race::kSendPlate, race::titlePlate(kit) + 1);   // K8 F1: the send of the title plate that closes the box's batch (not logged; with the send below the page's batches are exact, D1882)
  const std::uint32_t classText = u1b::bufferText(kit.context().frame, kFormatString, {u1b::FormatArg::text(exeText(kit.exeWord(0x305558 + asWord(classLine) * 4)))});
  const int classWidth = kit.textWidth(0x25E634, 0x11, classText);
  const std::uint32_t classColour = kit.colour(0x25E650, 0xEB);
  kit.text(0x25E668, 0x11, 0x140 - classWidth / 2, 0xCC, classText, classColour);
  kit.colourRestore(0x25E674, 0, 0xEB);

  kit.colourSave(0x25E680, 8, 0xEB);
  kit.colourFade(0x25E6AC, 0xEB, asInt(byteOf(f2i(kit.gauge(0x25E694, c - 0x3DE, 0x3C, 0x7F)))));
  race::lapList(kit, p.anim);
  kit.colourRestore(0x25E6C0, 8, 0xEB);
}

// The Grand Prix's chances line.
void drawRetireChances(Pause& p, int c, int chances) {
  MenuKit& kit = p.kit;
  if (-1 < chances && p.is(RaceMode::GrandPrix)) {
    const std::uint32_t line = chances == 0 ? u1b::bufferText(kit.context().frame, 0x32BF58, {u1b::FormatArg::number(1)})
                                            : u1b::bufferText(kit.context().frame, 0x32BF80, {u1b::FormatArg::number(chances + 1)});
    const int width = kit.textWidth(0x25E720, 6, line);
    kit.colourSave(0x25E740, 0, 0xE8);
    kit.colourFade(0x25E77C, 0xE8, asInt(byteOf(f2i(127.0f - kit.gaugeEased(0x25E75C, c - 0x28, 0x3C, 0x3C0, 0x3FC, 0x7F)))));
    const std::uint32_t colour = kit.colour(0x25E784, 0xE8);
    kit.text(0x25E79C, 0x12, 0x140 - width / 2, 0x10A, line, colour);
    kit.colourRestore(0x25E7A8, 0, 0xE8);
  }
}

// RETRY's and QUIT GP's two washes.
void drawRetireWashes(Pause& p, int c) {
  MenuKit& kit = p.kit;
  if (0x78 < c) {   // the choice's two washes: RETRY's row and QUIT GP's, one fading in, the other out
    if (p.timer() != 0x1E) p.timer() += 1;
    const int in = f2i(kit.gauge(0x25E810, asInt(p.timer()), 0x1E, 0x40));
    kit.fill(0x25E830, kStackRect, 0x1B8, (1 - p.cur()) * 0x14 + 0x18B, 0x78, 0x10, asWord(in << 24), 0xFFFFFF, 1);
    const int out = f2i(kit.gauge(0x25E864, 0x1E - asInt(p.timer()), 0x1E, 0x40));
    kit.fill(0x25E884, kStackRect, 0x1B8, p.cur() * 0x14 + 0x18B, 0x78, 0x10, asWord(out << 24), 0xFFFFFF, 1);
  }
}

// The two choices' labels sliding in, and the rule under them.
void drawRetireChoice(Pause& p, int c) {
  MenuKit& kit = p.kit;
  kit.colourSave(0x25E890, 0, 0xEB);
  kit.colourSave(0x25E8A4, 1, 0xE3);
  kit.colourFade(0x25E8D8, 0xEB, asInt(byteOf(f2i(127.0f - kit.gaugeEased(0x25E8C0, c - 0x28, 0x3C, 0x3C0, 0x3FC, 0x7F)))));
  kit.colourFade(0x25E90C, 0xE3, asInt(byteOf(f2i(127.0f - kit.gaugeEased(0x25E8F4, c - 0x28, 0x3C, 0x3C0, 0x3FC, 0x7F)))));
  const int labelX = f2i(kit.gauge(0x25E920, c - 0x28, 0x3C, 0x3C) + 400.0f);
  const std::uint32_t retryColour = kit.colour(0x25E944, 0xEB);
  kit.text(0x25E95C, 0x12, labelX, 0x18B, exeText(0x333E28), retryColour);
  const bool grandPrix = p.is(RaceMode::GrandPrix);
  const std::uint32_t quitColour = kit.colour(grandPrix ? 0x25E97C : 0x25E9A8, 0xEB);
  kit.text(grandPrix ? 0x25E994 : 0x25E9C0, 0x12, labelX, 0x19F, exeText(grandPrix ? 0x333E30 : 0x333E38), quitColour);   // QUIT GP in the Grand Prix, the other modes' second item otherwise
  const int ruleLength = f2i(kit.gauge(0x25E9D4, c - 0x28, 0x3C, 200));
  {
    const std::uint32_t a = kit.colour(0x25E9EC, 0xE3), b = kit.colour(0x25E9F8, 0xE3);
    gradientLine(kit, 0x25EA1C, 0x280, 0x19B, 0x280 - ruleLength, 0x19B, a, b, 0xFFFFFF);
  }
  kit.colourRestore(0x25EA28, 0, 0xEB);
  kit.colourRestore(0x25EA34, 1, 0xE3);
}

// QUIT GP's notice above the page.
void drawRetireNotice(Pause& p, int c) {
  MenuKit& kit = p.kit;
  if (p.cur() == 1 && p.is(RaceMode::GrandPrix)) {   // QUIT GP: the "Retired from Grand Prix" line settles above the page
    kit.colourSave(0x25EA60, 0, 0xEB);
    kit.colourFade(0x25EA94, 0xEB, asInt(byteOf(f2i(127.0f - kit.gauge(0x25EA74, c - 1000, 0x3C, 0x7F)))));
    const std::uint32_t retired = exeText(0x32BCB0);
    const int width = kit.textWidth(0x25EAA8, 5, retired);
    p.w[kPointerX] = asWord(0x140 - width / 2);
    p.w[kPointerY] = asWord(f2i(30.0f - kit.gauge(0x25EAD4, c - 1000, 0x3C, 0x1E)));
    const std::uint32_t colour = kit.colour(0x25EAF4, 0xEB);
    kit.text(0x25EB0C, 0x11, asInt(p.w[kPointerX]), asInt(p.w[kPointerY]) + 0xB2, retired, colour);
    kit.colourRestore(0x25EB18, 0, 0xEB);
  }
}

// One arrow's packet (`0x25ED84` to `0x25EF1C`, K10: docs/status/k10/retire.md): the GIF tag `0x2126C000_00008003` (registers 0x51) is one untextured, alpha-blended triangle of three vertices. Vertex k is
// the table's (x, y) pair `6 pass + 2 k` moved to the cursor's row (`0x14` a row) and, every 60 ticks, 0x14 to the right or back (the passes 1 and 2 opposite to pass 0); x is written in sixteenths, y in eighths
// of the GS's units, about the menus' draw offset (x 0x6C0, y 0xF20 in the frame's lines). Each vertex fetches the colour 0xE3; pass 2's red, green and blue are 0 (its alpha the colour's): the dark inner arrow.
// The kit's packet keeps the first two vertices as the game writes them; the triangle the builder draws is the `RaceTriangle` request of the same site (the packet is not logged).
constexpr Site kArrowPacket = 0x25EF1C, kArrowColour = 0x25EE98;   // the packet's kick (the request takes the same site: the builder pairs them by it) and the vertex's colour fetch
constexpr int kArrowColourId = 0xE3;
constexpr std::uint32_t kAlphaByte = 0xFF000000u;   // pass 2 keeps the colour's alpha alone
constexpr int kFrameThirdX = 0xC, kFrameThirdY = 0;   // the frame's two words after the copied table (pass 2's third vertex), written by the code after the copy

void retireArrow(Pause& p, int c, int pass, const std::array<int, kLeaveWords>& t) {
  constexpr int kBaseX = 0x8FE, kBaseY = 0x10B2, kOffsetX = 0x6C0, kOffsetY = 0xF20, kRowStep = 0x14, kSwing = 0x14;
  MenuKit& kit = p.kit;
  const std::size_t base = static_cast<std::size_t>(pass) * 6;
  const int phase = (c % 0x78) / 0x3C;
  const int swing = (pass < 1 ? phase % 2 : (phase + 1) % 2) * kSwing;
  std::array<std::uint32_t, 4> vertex{};
  std::array<std::uint32_t, 6> screen{};
  std::uint32_t colour = 0;
  for (std::size_t k = 0; k < 3; ++k) {
    const int x = swing + t[base + 2 * k] + kBaseX;
    const int y = p.cur() * kRowStep + t[base + 1 + 2 * k] + kBaseY;
    colour = kit.colour(kArrowColour, kArrowColourId);
    if (k < 2) {
      vertex[2 * k] = asWord(x * 0x10);
      vertex[2 * k + 1] = asWord(y * 8);
    }
    screen[2 * k] = asWord(x - kOffsetX);
    screen[2 * k + 1] = asWord(y - kOffsetY);
  }
  kit.directPacket(kArrowPacket, 0x8003, vertex);
  if (pass == 2) colour &= kAlphaByte;
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::RaceTriangle), kArrowPacket, {screen[0], screen[1], screen[2], screen[3], screen[4], screen[5], colour});
}

// The three arrows right of the choice: a pulse of two sizes (the table's y halves eased), the passes 2, 1 and 0. The table is the executable's 16 words at `0x32BF10`; the frame holds two more, 12 and 0 (the
// third vertex of pass 2), which the game writes after its copy. Then the page's three washes.
void drawRetireArrows(Pause& p, int c) {
  MenuKit& kit = p.kit;
  kit.colourSave(0x25EB4C, 1, 0xE3);
  kit.colourFade(0x25EB88, 0xE3, asInt(byteOf(f2i(127.0f - kit.gaugeEased(0x25EB68, c - 0x28, 0x3C, 0x3C0, 0x3FC, 0x7F)))));
  if (0x50 < c) {
    std::array<int, kLeaveWords> t{};
    for (std::uint32_t i = 0; i < 16; ++i) t[i] = asInt(kit.exeWord(0x32BF10 + i * 4));
    t[16] = kFrameThirdX;
    t[17] = kFrameThirdY;
    constexpr Site kScale0[2] = {0x25EBE0, 0x25EC30}, kScale[4] = {0x25EC7C, 0x25ECC8, 0x25ED14, 0x25ED60};
    const auto scale = [&](int value, Site site, int phase) { return f2i(static_cast<float>(value) * kit.gaugeEased(site, phase, 0x1E, 0x1E, 0x3B, 0xB) / 10.0f); };
    for (int pass = 2; pass >= 0; --pass) {
      if (pass == 0) {
        t[1] = scale(t[1], kScale0[0], (c + 0x3C) % 0x3C);
        t[3] = scale(t[3], kScale0[1], (c + 0x3C) % 0x3C);
      } else {
        t[7] = scale(t[1], kScale[0], c % 0x3C);
        t[9] = scale(t[3], kScale[1], c % 0x3C);
        t[13] = scale(t[7], kScale[2], c % 0x3C);
        t[15] = scale(t[9], kScale[3], c % 0x3C);
      }
      retireArrow(p, c, pass, t);
    }
  }
  kit.colourRestore(0x25EF2C, 1, 0xE3);
  kit.fill(0x25EF5C, kStackRect, 0, 0, 0x280, 0xA4, 0x80000000, 0xFFFFFF, 0);
  kit.fill(0x25EF8C, kStackRect, 0, 0x1C0, 0x280, -0xA4, 0x80000000, 0xFFFFFF, 0);
  kit.fill(0x25EFB4, kStackRect, 0, 0, 0x280, 0x1C0, 0x80200000, 0xFFFFFF, 1);
}

// The input: before counter 1000 Up and Down choose the row (a cue each), a decision jumps to 1000 (cue 2, the page fades); at 0x424 the page acts.
void stepRetireInput(Pause& p, int chances) {
  MenuKit& kit = p.kit;
  const MenuPad& pad = kit.pads().pad[0];
  const bool decided = p.count() < 0x3E9 && (p.count() < 0xA1 || p.timer() != 0x1E || pad.decision == 0);
  if (!decided) {
    if (p.count() == static_cast<int>(kRetireDecision)) {
      if (p.is(RaceMode::GrandPrix)) {
        const std::int32_t combined = kit.record().difficulty * 5 + static_cast<std::int32_t>(kit::ext::runner::prefixHalf(kit, 0x1E2D14A));
        race::pushHistoryOfMode(kit, 0x25F038, asWord(p.mode), race::kHistoryKindGrandPrix, asWord(combined), 0xE, kit::ext::runner::prefixHalf(kit, 0x1E2D14E));
      }
      if (p.cur() == 0) {   // RETRY: the race restarts (result 2)
        kit::ext::runner::setPrefixHalf(kit, 0x1E2D142, 1);
        p.result = 2;
        p.state() = kStateOpening;
        race::animationRelease(kit, 0x25F064, p.anim);
      } else if (p.is(RaceMode::GrandPrix)) {   // QUIT GP: the leave
        p.counter() = 0;
        p.state() = kStateLeave;
        p.cursor() = 0;
        race::animationRelease(kit, 0x25F08C, p.anim);
      } else {   // the other modes: the page waits for their handler's answer
        p.counter() -= 1;
      }
    } else if (p.count() < 1000) {
      kit.sound(0x25F0B0, SoundFn::Cue, {2, 0xFFFF, 3});
      p.counter() = 1000;
    }
  }
  if (p.count() < 1000 && -1 < chances) {
    const std::uint16_t pressed = pad.pressed;
    if ((pressed & 0x1000) != 0 && p.cur() == 1) {
      kit.sound(0x25F108, SoundFn::Cue, {0, 0xFFFF, 3});
      p.timer() = 0;
      p.cursor() = 0;
    }
    if ((pressed & 0x4000) != 0 && p.cur() == 0) {
      kit.sound(0x25F13C, SoundFn::Cue, {0, 0xFFFF, 3});
      p.timer() = 0;
      p.cursor() = 1;
    }
  }
  if ((p.timer() < 0x1E || p.count() < 0x118) && pad.decision != 0) {
    p.counter() = 0x119;
    p.timer() = 0x1E;
  }
  if (chances == -1) p.cursor() = 1;
  const bool wrap = p.count() == 0x118;
  p.counter() += 1;
  if (wrap) p.counter() = 0xA0;
}

}  // namespace

// 0x25CCC0, state 3: the retire page. The lap times of the race (`0x2C2B88`), the class line, and RETRY / QUIT GP with the choice's two washes. The cursor row 0 is RETRY, 1 QUIT GP.
void stateRetirePage(Pause& p) {
  const int c = p.count();
  drawRetireTitle(p, c);
  drawRetireClassAndLaps(p, c);
  const int chances = chancesLeft(p);
  drawRetireChances(p, c, chances);
  drawRetireWashes(p, c);
  drawRetireChoice(p, c);
  drawRetireNotice(p, c);
  race::send(p.kit, 0x25EB38, race::kSendPacket0 + 4 * 3);   // K8 F1: the send that closes the lap rows, the chances line and RETRY / QUIT GP (the common file's packet 3: font 0x12; not logged)
  drawRetireArrows(p, c);
  stepRetireInput(p, chances);
}

// 0x25CCC0, state 4: the leave. The page fades for 460 ticks (a decision cuts it to 400), then the record's event log is told, the menus' Grand Prix runner is entered and the pause ends (result 4).
void stateLeave(Pause& p) {
  MenuKit& kit = p.kit;
  if (p.count() < 400 && kit.listConfirm(0x25F1CC, 0) != 0) p.counter() = 400;
  if (0x1CB < p.count()) {
    const int classWord = static_cast<std::int16_t>(kit::ext::runner::prefixHalf(kit, 0x1E2D14A));
    const std::int32_t kind = classWord != 0 ? (classWord == 5 ? 2 : 1) : 0;
    const std::int32_t combined = kit.record().difficulty * 5 + classWord;
    const bool over = chancesLeft(p) == -1;
    race::raiseAward(kit, over ? 0x25F230 : 0x25F26C, over ? 10 : 9, kind, combined, 0);
    p.state() = kStateOpening;
    kit.word(word::kSubMode) = 0;
    if (p.is(RaceMode::GrandPrix)) {
      kit::ext::runner::setPrefixHalf(kit, 0x1E2D14E, 0);
      kit.enterScreen(0x25F2A4, 0x1B, 5, 1);
      kit.word(word::kState) = 0x11;
      kit.word(blockIndex(0x1E30870)) = 1;
      kit.word(blockIndex(0x1E30850)) = 0;
    }
    kit.word(word::kPrelude) = kPreludeNone;
    p.result = 4;
  }
  race::leaveText(kit, 0x25F2D8, p.count(), kit.state().outside[kOutsideLetters], 0x1FFFB00);
  kit.fill(0x25F324, kStackRect, 0, 0, 0x280, 0xA4, 0x80000000, 0xFFFFFF, 0);
  kit.fill(0x25F354, kStackRect, 0, 0x1C0, 0x280, -0xA4, 0x80000000, 0xFFFFFF, 0);
  kit.fill(0x25F74C, kStackRect, 0, 0, 0x280, 0x1E8, 0x80200000, 0xFFFFFF, 1);
  p.counter() += 1;
}

}  // namespace kamata::ui::menu::pause_game
