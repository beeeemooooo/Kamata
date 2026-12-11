// The race HUD's layout, first stage (src/render/hud/hud_layout.h): hand cases over the numbers of the owner's race at tick 4,884 (place 9 of 14, 141 mph, the lap record 0'59"765, the
// total time 0'02"773 and the first lap row at the same time; the picture is Fukami's `t-4806.png`) and the refusals. No byte of the game is in it: the sprite table is made up, with
// the one thing the layout reads from it (the width of the speed digit). The check against the generated `0x2538F0` and `0x2524E0` is V0 (`v0_hud_layout`).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <variant>
#include <vector>

#include "check.h"
#include "assets/hud/hud_files.h"
#include "render/hud/hud_layout.h"

using namespace kamata;
using namespace kamata::render::hud;

namespace {

const ColourRef kDimmedColour{false, 0x4C808080u}, kTextColour{true, 0xEB}, kShadowColour{false, 0x60101010u};   // (braces hold commas: named for CHECK)

constexpr std::int32_t kSpeedDigitWidth = 20;   // the width of the speed digit of kind 0 (made up)
// A made-up fade curve (a straight ramp of 20 steps from 0 to 200; the game's own table is the one in formats/HUD.md 6, checked by `hud_fade_unit`).
const FadeTable kFade = {0, 11, 21, 32, 42, 53, 63, 74, 84, 95, 105, 116, 126, 137, 147, 158, 168, 179, 189, 200};
const LayoutArt kLayoutArt{.speedDigitWidth = kSpeedDigitWidth, .rankLimit = 4, .signs = {"QUALIFYING RANK", "SECTION TIME", "WARNING!", "COUNTDOWN TO GAME OVER", "RACE INFORMATION", "TIME ATTACK INFORMATION", "R.T.SOLVALOU"}, .messageText = "WRONG   WAY", .timeUpText = "TIME UP", .rivalWidth = 100, .fade = kFade,
                          .countdown = {.goText = "   GO", .ringDegree = 0.017453292f, .ringStep = 14.4f, .ringHalfTurn = 3.1415927f, .ringSqueeze = 0.96f, .ringLength = 0.3f, .digitScale = 2.2f,
                                        .digitDegree = 0.017453292f, .digitQuarter = 1.5707964f, .goX = 321.0f, .goGrowth = 0.28f, .goDegree = 0.017453292f}};

view::HudFacts raceFacts() {
  view::HudFacts hud;
  hud.kind = 0;
  hud.lapRowCount = 3;
  hud.raceMode = core::RaceMode::GrandPrix;
  hud.manual = 1;
  hud.gear = 3;
  hud.place = 9;
  hud.lap = 1;
  hud.lapThreshold = 3;
  hud.shownSpeed = 228;
  hud.revs = 6153;
  hud.lit = true;
  hud.bestLap = 59765;
  hud.total = 2773;
  hud.lapRows = {2773, 0, 0, 0, 0};
  return hud;
}

std::vector<draw::Sprite> sprites(const std::vector<HudDraw>& draws) {
  std::vector<draw::Sprite> out;
  for (const HudDraw& d : draws)
    if (const auto* s = std::get_if<draw::Sprite>(&d)) out.push_back(*s);
  return out;
}

template <class Call>
std::size_t count(const std::vector<HudDraw>& draws) {
  std::size_t n = 0;
  for (const HudDraw& d : draws) n += std::holds_alternative<Call>(d) ? 1 : 0;
  return n;
}

void theTachometerShowsTheSpeedAndGear() {
  const auto draws = layoutHud(raceFacts(), 14, kLayoutArt);
  CHECK(draws.ok());
  if (!draws.ok()) return;
  CHECK(std::holds_alternative<draw::Pointer>(draws.value[0]));
  const auto s = sprites(draws.value);
  // The face, the AT/MT mark (sprite 3 + manual), the gear (column = gear), the speed 228 x 62 = 14,136: the digits 1, 4, 1 at 0, one width and two widths.
  CHECK(s[0].index == 2 && s[1].index == 4 && s[2].index == 5 && s[2].column == 3);
  CHECK(s[3].index == 6 && s[3].x == 0 && s[3].column == 1 && s[4].x == 20 && s[4].column == 4 && s[5].x == 40 && s[5].column == 1);
  CHECK(s[6].index == 7 && s[7].index == 1 && s[8].index == 0 && s[8].colour == kDimmedColour);
  CHECK(count<draw::Upload>(draws.value) == 4);   // the two panel packets (lit), the backdrop and the race sheet
}

void theMapMarkersNameTheirCars() {
  const auto draws = layoutHud(raceFacts(), 14, kLayoutArt);
  CHECK(draws.ok() && count<draw::Map>(draws.value) == 2);   // the menu race: the player's marker and the leader's
  if (!draws.ok()) return;
  std::vector<draw::Map> maps;
  for (const HudDraw& d : draws.value)
    if (const auto* m = std::get_if<draw::Map>(&d)) maps.push_back(*m);
  CHECK(maps[0].marker == 0 && maps[0].colour.value == 0xE2 && maps[1].marker == 1 && maps[1].colour.value == 0xD0);
}

// The first-lap sign (hud.md 9.5): text, a rule under it and the rank's sprite, at the original's places, from the timer's 0x78 on (a fade of 0x1E ticks in and out).
void theFirstLapSignShowsItsTextRuleAndRank() {
  view::HudFacts hud = raceFacts();
  hud.banner = {4, 0, 0x78 + 0x40};
  const auto draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && count<draw::Text>(draws.value) == 1 && count<draw::Stroke>(draws.value) == 1);
  if (!draws.ok()) return;
  const draw::Text* text = nullptr;
  const draw::Stroke* stroke = nullptr;
  const draw::Sprite* rank = nullptr;
  for (const HudDraw& d : draws.value) {
    if (const auto* t = std::get_if<draw::Text>(&d)) text = t;
    if (const auto* s = std::get_if<draw::Stroke>(&d)) stroke = s;
    if (const auto* p = std::get_if<draw::Sprite>(&d); p != nullptr && p->index == 0x111) rank = p;
  }
  CHECK(text != nullptr && text->font == 0x10 && text->x == 0x41 && text->y == 0x178 && text->text == "QUALIFYING RANK" && text->colour.alpha == 0x80);
  CHECK(stroke != nullptr && stroke->x == 0x1A && stroke->y == 0x187 && stroke->length == 0x118 - 0x1A);
  CHECK(rank != nullptr && rank->x == 0xA4 && rank->y == 0x18E && rank->column == 4);   // the column is the art's rank
  hud.banner.timer = 0x78 + 0x0F;   // half way into the fade in
  const auto fading = layoutHud(hud, 14, kLayoutArt);
  CHECK(fading.ok() && count<draw::Text>(fading.value) == 1);
  if (fading.ok()) {
    const auto at = std::find_if(fading.value.begin(), fading.value.end(), [](const HudDraw& d) { return std::holds_alternative<draw::Text>(d); });
    CHECK(at != fading.value.end() && std::get<draw::Text>(*at).colour.alpha == 0x41);   // 127 less the curve's 63.5, cut to 63, taken off 0x80
  }
  hud.banner.timer = 0x77;          // before the sign starts: only the pre-banner line (one text and its rule), not the sign's own text and rule
  const auto before = layoutHud(hud, 14, kLayoutArt);
  CHECK(before.ok() && count<draw::Text>(before.value) == 1 && count<draw::Stroke>(before.value) == 1);
  hud.banner = {9, 0, 0x100};       // a kind the original has no sign for: nothing
  const auto other = layoutHud(hud, 14, kLayoutArt);
  CHECK(other.ok() && count<draw::Text>(other.value) == 0);
}

// The message line (hud.md 9.6) at its clock: absent without a clock, a ghost and the line while it fades in, the line and two full lines at rest, one line and shorter lines fading out.
void theMessageLineFollowsItsClock() {
  view::HudFacts hud = raceFacts();
  hud.messageShown = -1;
  const auto none = layoutHud(hud, 14, kLayoutArt);
  CHECK(none.ok() && count<draw::MeshText>(none.value) == 0);

  hud.messageShown = 10;   // fading in: a ghost 20 to the left, the line where it rests, a ghost 20 to the right
  const auto rising = layoutHud(hud, 14, kLayoutArt);
  CHECK(rising.ok() && count<draw::MeshText>(rising.value) == 3);
  if (rising.ok()) {
    const auto& left = std::get<draw::MeshText>(rising.value[0]);
    const auto& line = std::get<draw::MeshText>(rising.value[1]);
    const auto& right = std::get<draw::MeshText>(rising.value[2]);
    CHECK(left.x == 0x50 - 20 && left.y == 246 && left.scale == 0 && line.x == 0x50 && line.scale == 0 && right.x == 0x50 + 20 && line.text == "WRONG   WAY");
    CHECK(left.colour.fromTable && left.colour.value == 0xE3 && left.colour.alpha == right.colour.alpha && left.colour.alpha < line.colour.alpha && line.colour.alpha < 0x80);
  }

  hud.messageShown = 0x35;   // at rest: full text, two lines across the screen from both edges
  const auto steady = layoutHud(hud, 14, kLayoutArt);
  CHECK(steady.ok() && count<draw::MeshText>(steady.value) == 1 && count<draw::Stroke>(steady.value) == 2);
  if (steady.ok()) {
    const draw::MeshText* text = nullptr;
    std::vector<draw::Stroke> lines;
    for (const HudDraw& d : steady.value) {
      if (const auto* t = std::get_if<draw::MeshText>(&d)) text = t;
      if (const auto* l = std::get_if<draw::Stroke>(&d); l != nullptr && l->colour.value == 0xE3) lines.push_back(*l);
    }
    CHECK(text != nullptr && text->scale == 2 && text->colour.alpha == 0x80);
    CHECK(lines.size() == 2 && lines[0].x == 0 && lines[0].y == 0xFC && lines[0].length == 0x280 && lines[0].colour.alpha == 0x7F);
    CHECK(lines.size() == 2 && lines[1].x == 0 && lines[1].y == 0x100 && lines[1].length == 0x280);
  }

  hud.messageShown = 100;   // fading out: the lines have drawn back
  const auto falling = layoutHud(hud, 14, kLayoutArt);
  CHECK(falling.ok() && count<draw::MeshText>(falling.value) == 1);
  if (falling.ok()) {
    const auto at = std::find_if(falling.value.begin(), falling.value.end(), [](const HudDraw& d) { return std::holds_alternative<draw::MeshText>(d); });
    CHECK(at != falling.value.end() && std::get<draw::MeshText>(*at).scale == 1 && std::get<draw::MeshText>(*at).colour.alpha < 0x80);
    const auto line = std::find_if(falling.value.begin(), falling.value.end(), [](const HudDraw& d) { const auto* l = std::get_if<draw::Stroke>(&d); return l != nullptr && l->colour.value == 0xE3; });
    CHECK(line != falling.value.end() && std::get<draw::Stroke>(*line).length > 0 && std::get<draw::Stroke>(*line).length < 0x280);
  }
  hud.messageShown = 0x78;   // the clock ran out
  const auto over = layoutHud(hud, 14, kLayoutArt);
  CHECK(over.ok() && count<draw::Stroke>(over.value) == count<draw::Stroke>(none.value));
}

// The fallback signs (hud.md 9.7, ours): each kind of banner gives its caption and value as text in the sign font and the panel behind; the results give their caption; the first-lap sign has the
// panel too, drawn last (behind). A sign outside its window draws nothing.
void theSignsAndTheirFallbacks() {
  const auto texts = [](const std::vector<HudDraw>& draws) {
    std::vector<std::string> out;
    for (const HudDraw& d : draws)
      if (const auto* t = std::get_if<draw::Text>(&d)) out.push_back(t->text);
    return out;
  };
  view::HudFacts hud = raceFacts();
  hud.banner = {0, 59765, 0x78 + 0x40};   // kind 0, the lap sign (exact since k3-hud2, hud.md 9.10: the owner's frame 11,106; it reads +1'12"875 with column 0xC): the rival's name and the time 0'59"765 in ten glyph sprites, the panel last
  auto draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && texts(draws.value) == std::vector<std::string>{"R.T.SOLVALOU"} && count<draw::Panel>(draws.value) == 1);
  if (draws.ok()) CHECK(std::holds_alternative<draw::Panel>(draws.value.back()));   // the panel is the last call: behind everything
  const auto glyphColumns = [](const std::vector<HudDraw>& list) {   // the time's glyphs: sprite 0x111, by column and place
    std::vector<std::vector<std::int32_t>> out;
    for (const HudDraw& d : list)
      if (const auto* s = std::get_if<draw::Sprite>(&d))
        if (s->index == 0x111) out.push_back({s->column, s->x, s->y});
    return out;
  };
  if (draws.ok()) {   // 0'59"765: the blank and the lap's mark (0xC) share a place (the blank's advance is 0), then 0 ' 5 9 " 7 6 5, each at the previous place plus its advance
    const auto glyphs = glyphColumns(draws.value);
    const std::vector<std::vector<std::int32_t>> want = {{0xE, 0x50, 0x16E}, {0xC, 0x50, 0x16E}, {0, 0x62, 0x16E}, {10, 0x74, 0x16E}, {5, 0x7F, 0x16E}, {9, 0x91, 0x16E}, {0xB, 0xA3, 0x16E}, {7, 0xB3, 0x16E}, {6, 0xC5, 0x16E}, {5, 0xD8, 0x16E}};
    CHECK(glyphs == want);
  }
  hud.banner = {1, 72875, 0x78 + 0x40};   // the gain sign (kind 1, not seen in a frame: the lap sign's code with the kind's mark 0xD): +1'12"875
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && texts(draws.value) == std::vector<std::string>{"R.T.SOLVALOU"});
  if (draws.ok()) {
    const auto glyphs = glyphColumns(draws.value);
    CHECK(glyphs.size() == 10 && glyphs[0] == std::vector<std::int32_t>({0xE, 0x50, 0x16E}) && glyphs[1] == std::vector<std::int32_t>({0xD, 0x50, 0x16E}) && glyphs[2] == std::vector<std::int32_t>({1, 0x5B, 0x16E}));
    CHECK(glyphs[9] == std::vector<std::int32_t>({5, 0xC7, 0x16E}));
  }
  hud.banner = {0, 600000 + 59765, 0xF0};   // a time of 10 minutes or more (the tens replace the blank and the row shifts by -0x10) and the late timer (the arrow and badge are leaving)
  draws = layoutHud(hud, 14, kLayoutArt);
  if (draws.ok()) {
    const auto glyphs = glyphColumns(draws.value);
    CHECK(glyphs.size() == 10 && glyphs[0] == std::vector<std::int32_t>({0xC, 0x40, 0x16E}) && glyphs[1] == std::vector<std::int32_t>({1, 0x52, 0x16E}));
    std::vector<std::int32_t> arrow;   // the arrow (sprite 0xFD) is drawn 0xED - 0xF0 = 3 steps into its slide: x = 0xFA - 3 * 3
    for (const HudDraw& d : draws.value)
      if (const auto* s = std::get_if<draw::Sprite>(&d))
        if (s->index == 0xFD) arrow.push_back(s->x);
    CHECK(arrow == std::vector<std::int32_t>({0xFA - 3 * 3}));
  }
  hud.banner = {4, 0, 0x50};   // the pre-banner line (hud.md 9.11): the arrow, "RACE INFORMATION" and a rule from 0x32 to 0x109; the other signs' text is longer and so is its rule
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && texts(draws.value) == std::vector<std::string>{"RACE INFORMATION"} && count<draw::Panel>(draws.value) == 0);
  if (draws.ok()) {
    const auto& rule = std::get<draw::Stroke>(draws.value.back());
    CHECK(rule.x == 0x32 && rule.length == 0x109 - 0x32 && rule.y == 0x1A9);
    const auto& arrow = *std::find_if(draws.value.begin(), draws.value.end(), [](const HudDraw& d) { const auto* s = std::get_if<draw::Sprite>(&d); return s != nullptr && s->index == 0xFD; });
    CHECK(std::get<draw::Sprite>(arrow).x == 0x18 && std::get<draw::Sprite>(arrow).y == 0x192 && std::get<draw::Sprite>(arrow).column == 3);
  }
  hud.banner = {2, -91500, 0x40};   // a negative value prints as the C format does (the time left is never negative)
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && texts(draws.value).back() == "-31\"-500");
  hud.banner = {2, 91000, 0x20};   // the time sign shows no pre-banner line (its own rise instead), and a negative timer none at all
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && std::none_of(draws.value.begin(), draws.value.end(), [](const HudDraw& d) { const auto* s = std::get_if<draw::Sprite>(&d); return s != nullptr && s->index == 0xFD; }));
  hud.banner = {4, 0, -1};
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && count<draw::Text>(draws.value) == 0 && count<draw::Stroke>(draws.value) == 0);
  hud.banner = {4, 0, 0x50};   // the alphas: the text's the truncated ramp (t - 0x28 = 0x28 of the rise 0x1E: on the plateau 0x7F), the rule 0x80 less 127 less it
  draws = layoutHud(hud, 14, kLayoutArt);
  if (draws.ok()) {
    const auto& text = *std::find_if(draws.value.begin(), draws.value.end(), [](const HudDraw& d) { return std::holds_alternative<draw::Text>(d); });
    CHECK((std::get<draw::Text>(text).colour.value >> 24) == 0x7F && std::get<draw::Stroke>(draws.value.back()).colour.value >> 24 == 0x80);
  }
  hud.banner = {3, 0, 0x50};
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && texts(draws.value) == std::vector<std::string>{"TIME ATTACK INFORMATION"} && std::get<draw::Stroke>(draws.value.back()).length == 0x176 - 0x32);
  hud.banner = {1, 5001, 0x77};   // before 0x78 the sign is not drawn (only the pre-banner line, tested above)
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && count<draw::Panel>(draws.value) == 0);
  hud.banner = {3, 59765, 0x78 + 0x40};   // the section sign: the caption, the section time, the difference from the stored time and the stored time (D203)
  hud.section = 1;   // the car's word +0x208: the section is (1 + 2) % 3 = 0, shown as S1, its stored time bestSections[0]
  hud.bestSections = {61000, 1, 2};
  draws = layoutHud(hud, 14, kLayoutArt);
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && texts(draws.value) == (std::vector<std::string>{"SECTION TIME", "\aS1 :0\a'\a59\a\"\a765\a", "-0'01\"235", "\aF  :1\a'\a01\a\"\a000\a"}));   // the row in the narrow digits (0x32B8F8), the difference (0x32B920) and the stored time (0x32B930)
  hud.bestSections = {50000, 1, 2};
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && texts(draws.value)[2] == "+0'09\"765");   // under the stored time is `-`, over it `+` (0x32B910)
  hud.bestSections = {0x7FFFFFFF, 1, 2};   // the start value: the difference is the wrapped subtraction
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && texts(draws.value)[2] == "-35790'23\"882");
  hud.banner = {2, 91000, 0x40};   // the time sign: its two lines and a rule, and it rises from the timer's start
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && texts(draws.value) == (std::vector<std::string>{"WARNING!", "COUNTDOWN TO GAME OVER", "31\"000"}) && count<draw::Stroke>(draws.value) == 1);   // and the time row (0x333D60: the seconds of the minute and the thousandths)
  if (draws.ok()) {   // the time sign's two lines are word 0xEA, its row 0xE8 and its rule 0xEC, at full alpha once the rise is over
    for (const HudDraw& d : draws.value) {
      if (const auto* t = std::get_if<draw::Text>(&d)) CHECK(t->colour.value == (t->text == "31\"000" ? 0xE8u : 0xEAu) && t->colour.alpha == 0x80);
      if (const auto* r = std::get_if<draw::Stroke>(&d)) CHECK(r->colour.value == 0xEC && r->colour.alpha == 0x80);
    }
  }
  hud.banner = {0, 3, 0x77};   // before the sign starts: no panel, only the pre-banner line
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && count<draw::Panel>(draws.value) == 0 && texts(draws.value) == std::vector<std::string>{"TIME ATTACK INFORMATION"});
  hud.banner = {4, 0, 0x78 + 0x40};   // the first-lap sign has the panel as well, at the alpha 0x40 of the original's band at its plateau (0x25B1B0(alpha << 24 | 0x606060))
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && count<draw::Panel>(draws.value) == 1);
  if (draws.ok()) {
    const auto& panel = std::get<draw::Panel>(draws.value.back());
    CHECK(!panel.colour.fromTable && panel.colour.value == (0x40u << 24 | 0x606060u));
  }
  hud.banner = {};
  hud.results = 14;
  draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && texts(draws.value).empty() && count<draw::MeshText>(draws.value) == 3 && count<draw::Panel>(draws.value) == 0);   // the TIME UP banner under 0x1E: three copies, no panel
  if (draws.ok()) {   // at counter 14 the copies are 0x1E - 14 = 16 apart (84, 100, 116), word 0xE2, the middle one fading with amplitude 0x60 against the sides' 0x30
    std::vector<const draw::MeshText*> copies;
    for (const HudDraw& d : draws.value)
      if (const auto* m = std::get_if<draw::MeshText>(&d)) copies.push_back(m);
    CHECK(copies.size() == 3 && copies[0]->x == 84 && copies[1]->x == 100 && copies[2]->x == 116 && copies[0]->scale == 3 && copies[1]->colour.value == 0xE2);
    CHECK(copies[1]->colour.alpha > copies[0]->colour.alpha && copies[0]->colour.alpha == copies[2]->colour.alpha);
  }
  hud.results = 0x40;
  draws = layoutHud(hud, 14, kLayoutArt);
  if (draws.ok()) {   // at rest: the caption and its glow, and the two lines
    CHECK(count<draw::MeshText>(draws.value) == 2 && count<draw::Stroke>(draws.value) == 2);
    std::vector<const draw::MeshText*> meshes;   // the glow follows the caption: word 0xE6, the scale after the rest's, a few units across and down
    for (const HudDraw& d : draws.value)
      if (const auto* m = std::get_if<draw::MeshText>(&d)) meshes.push_back(m);
    CHECK(meshes.size() == 2);
    if (meshes.size() != 2) return;
    const auto* caption = meshes[0];
    const auto* glow = meshes[1];
    CHECK(caption->colour.value == 0xE2 && caption->scale == 4 && glow->colour.value == 0xE6 && glow->scale == 5 && glow->x >= 100 && glow->x <= 106 && glow->y >= 0xF6 && glow->y <= 0xF8);
    const auto* line = &std::get<draw::Stroke>(draws.value.back());
    CHECK(line->length == 0x280 && line->x == 0);   // the second line has grown across the screen by now (both are as long as the screen)
  }
}

void thePlaceAndTheCarCount() {
  const auto draws = layoutHud(raceFacts(), 14, kLayoutArt);
  CHECK(draws.ok());
  if (!draws.ok()) return;
  const auto s = sprites(draws.value);
  // Place 9 is one digit (cell 4 of row 1 of the grid of five), drawn twice, the second a shadow six pixels over; the car count 14 is two digits.
  bool place = false, shadow = false, tens = false, units = false;
  for (const auto& d : s) {
    if (d.index == 0xEE && d.x == 0x1E6 && d.y == 0x18 && d.column == 4 && d.row == 1 && d.colour == kTextColour) place = true;
    if (d.index == 0xEE && d.x == 0x1E6 + 6 && d.y == 0x18 + 6 && d.column == 4 && d.row == 1 && d.colour == kShadowColour) shadow = true;
    if (d.index == 0xF0 && d.x == 0x237 && d.column == 1) tens = true;
    if (d.index == 0xF0 && d.x == 0x245 && d.column == 4) units = true;
  }
  CHECK(place && shadow && tens && units);
}

void theTimeRowsAreGlyphsOfMilliseconds() {
  const auto draws = layoutHud(raceFacts(), 14, kLayoutArt);
  CHECK(draws.ok());
  if (!draws.ok()) return;
  // The first lap row (row 3 at (0x1FA, 100)) reads "1: 0'02"773": the label blank-1-colon, minutes 0, mark, seconds 0 2, mark, 7 7 3 (glyph columns 10 and 11 are the marks).
  const std::int32_t expected[11] = {0x14, 1, 0xD, 0, 10, 0, 2, 0xB, 7, 7, 3};
  const std::int32_t offsets[11] = {-0x24, -0x14, -4, 10, 0x1A, 0x1F, 0x2F, 0x3E, 0x49, 0x59, 0x69};
  int found = 0;
  for (const auto& d : sprites(draws.value)) {
    if (d.index != 0xF1 || d.y != 100) continue;
    for (int k = 0; k < 11; ++k)
      if (d.x == 0x1FA + offsets[k] && d.column == expected[k]) ++found;
  }
  CHECK(found == 11);
  // The lap record row (row 0) is the same time as 0'59"765: minutes 0, seconds 5 9, then 7 6 5.
  int record = 0;
  const std::int32_t recordExpected[11] = {0x14, 0x14, 0x14, 0, 10, 5, 9, 0xB, 7, 6, 5};
  for (const auto& d : sprites(draws.value)) {
    if (d.index != 0xF1 || d.y != 0x72) continue;
    for (int k = 0; k < 11; ++k)
      if (d.x == 0x28 + offsets[k] && d.column == recordExpected[k]) ++record;
  }
  CHECK(record == 11);
  // An empty row is dashes (column 12) in the digits' places.
  bool dashes = false;
  for (const auto& d : sprites(draws.value))
    if (d.index == 0xF1 && d.y == 100 + 0x14 && d.column == 0xC) dashes = true;
  CHECK(dashes);
}

void theSectionRaceShowsTheLapInPlaceOfThePlace() {
  view::HudFacts hud = raceFacts();
  hud.raceMode = core::RaceMode::TimeAttack;
  hud.lap = 7;
  const auto draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok());
  if (!draws.ok()) return;
  bool three = false;
  for (const auto& d : sprites(draws.value))
    if (d.index == 0xEE && d.x == 0x1E6 && d.column == 3 && d.row == 0) three = true;   // the lap is clamped to 3
  CHECK(three);
  bool label = false;
  for (const auto& d : sprites(draws.value)) label = label || d.index == 0xF3;
  CHECK(label);
}

void theLapOnlyRaceStopsAfterTheTachometer() {
  view::HudFacts hud = raceFacts();
  hud.raceMode = core::RaceMode::FreeRun;
  const auto draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok() && count<draw::Map>(draws.value) == 0 && count<draw::Frame>(draws.value) == 0 && sprites(draws.value).size() == 9);
}

// The duel (K6 M4): the player's marker, then one rival marker coloured by the opponent (the word 0xD1 + the opponent), or the four computer cars' markers in Battle Royal (the game's order 3, 0, 2, 1).
void theDuelMarksItsRivals() {
  view::HudFacts hud = raceFacts();
  hud.raceMode = core::RaceMode::Duel;
  hud.opponent = 2;
  hud.rivals = 1;
  auto draws = layoutHud(hud, 2, kLayoutArt);
  std::vector<draw::Map> maps;
  const auto collect = [&](const std::vector<HudDraw>& list) {
    maps.clear();
    for (const HudDraw& d : list) {
      if (const auto* m = std::get_if<draw::Map>(&d)) maps.push_back(*m);
    }
  };
  if (draws.ok()) collect(draws.value);
  CHECK(draws.ok() && maps.size() == 2 && maps[0].marker == view::kPlayerMarker && maps[1].marker == view::kRivalMarker && maps[1].colour.fromTable && maps[1].colour.value == 0xD3);
  hud.opponent = 4;
  hud.rivals = view::kMaxRivals;
  draws = layoutHud(hud, 5, kLayoutArt);
  if (draws.ok()) collect(draws.value);
  CHECK(draws.ok() && maps.size() == 5 && maps[1].colour.value == 0xD4 && maps[2].colour.value == 0xD1 && maps[3].colour.value == 0xD3 && maps[4].colour.value == 0xD2);
  CHECK(maps[1].marker == view::kRivalMarker && maps[4].marker == view::kRivalMarker + 3);
}

// The two-player race (K6 M4): the frame's four rules, the timer panel, then the player's HUD `player * 0xE0` rows down. Proved against the generated `0x217E78` and `0x2538F0` by `v0_hud_layout`; the rules
// (`0x218060`) are checked here: rows 0xDF to 0xE2 across the screen, the table's word 0xF6.
void theTwoPlayerRaceHasItsRulesTimerPanelAndPlayerRows() {
  view::HudFacts hud = raceFacts();
  hud.raceMode = core::RaceMode::TwoPlayers;
  hud.kind = assets::kTwoPlayerHudKind;
  hud.timeLimit = 107999;   // thirty minutes less one frame: with the 60 frames added, 30:00
  hud.lap = 2;
  hud.lapThreshold = 3;
  for (std::int32_t player = 0; player < 2; ++player) {
    hud.player = player;
    const auto layout = layoutHudAnchored(hud, 6, kLayoutArt);
    CHECK(layout.ok());
    if (!layout.ok()) continue;
    const auto& draws = layout.value.draws;
    std::vector<draw::Stroke> rules;
    for (const HudDraw& d : draws) {
      if (const auto* r = std::get_if<draw::Stroke>(&d)) rules.push_back(*r);
    }
    CHECK(rules.size() == 4 && rules[0].y == 0xDF && rules[3].y == 0xE2 && rules[0].length == 640 && rules[0].colour.fromTable && rules[0].colour.value == 0xF6);
    CHECK(std::holds_alternative<draw::Stroke>(draws.front()));   // (no start countdown here: the rules come first)
    // The player's own sprites are `player * 0xE0` rows down, but for the tachometer's `kind | 1` sprite (row 0 for both: the original's literal).
    std::int32_t digitsBelow = 0, labels = 0;
    for (const HudDraw& d : draws) {
      const auto* s = std::get_if<draw::Sprite>(&d);
      if (s == nullptr) continue;
      if (s->index == 0xF1 && s->x >= 0x21A && s->y == 0x45 + player * 0xE0) ++digitsBelow;
      if (s->index == 0xF9) {
        ++labels;
        CHECK(s->y == -0x76 + player * 0xE0);
      }
      if (s->index == (assets::kTwoPlayerHudKind * 8 | 1)) CHECK(s->y == 0 || s->y == player * 0xE0);   // sprite 0xD9 is the `kind | 1` sprite (row 0 for both players) and the rev light (the player's row)
      if (s->index == 0xDA) CHECK(s->y == player * 0xE0);   // the face
    }
    CHECK(digitsBelow == 5 && labels == 1);   // the limit's digits: 3, 0, the colon, 0, 0 (the minutes' tens blank only at 0)
  }
  hud.player = 2;
  CHECK(!layoutHud(hud, 6, kLayoutArt).ok());   // only two players
}

void whatIsNotLaidOutIsRefused() {
  view::HudFacts hud = raceFacts();
  hud.raceMode = core::RaceMode::TwoPlayers;
  CHECK(!layoutHud(hud, 14, kLayoutArt).ok());
  hud = raceFacts();
  hud.lapRowCount = 6;
  CHECK(!layoutHud(hud, 14, kLayoutArt).ok());
  for (const std::int32_t kind : {-1, assets::kLargestHudKind + 1, assets::kTwoPlayerHudKind}) {   // only the game's 27 kinds are one-player kinds
    hud = raceFacts();
    hud.kind = kind;
    CHECK(!layoutHud(hud, 14, kLayoutArt).ok());
  }
  for (std::int32_t kind = 0; kind <= assets::kLargestHudKind; ++kind) {   // every one of them is laid out, the sweep and reel kinds too
    hud = raceFacts();
    hud.kind = kind;
    CHECK(layoutHud(hud, 14, kLayoutArt).ok());
  }
}

// Kinds 0x13 and 0x14 differ from the plain digits (`0x2524E0`, formats/HUD.md 7).
std::vector<draw::Sprite> spritesOf(const view::HudFacts& hud) {
  std::vector<draw::Sprite> out;
  const auto layout = layoutHud(hud, 14, kLayoutArt);
  if (!layout.ok()) return out;
  for (const HudDraw& call : layout.value) {
    if (const auto* s = std::get_if<draw::Sprite>(&call)) out.push_back(*s);
  }
  return out;
}

void theSweepAndReelKindsAreLaidOutAsTheOriginalDoes() {
  view::HudFacts hud = raceFacts();
  hud.kind = 0x13;
  hud.player = 0;
  hud.revs = 12345;
  hud.shownSpeed = 17;   // speed 17 * 0x3E = 1054: hundreds 0, tens 1 (1054 / 1000 % 10), units 0 (1054 / 100 % 10)
  const std::vector<draw::Sprite> sweep = spritesOf(hud);
  const std::int32_t digitSprite = 0x13 * 8 + 6;
  std::vector<draw::Sprite> revDigits, speedDigits;
  for (const draw::Sprite& s : sweep) {
    if (s.index != digitSprite) continue;
    (s.y == -0x2E ? revDigits : speedDigits).push_back(s);
  }
  // The revs 12345 from the units: 5, 4, 3, 2 at x 0x22, 0x16, 0xA, -2 (12 apart), then the 1 at -0xD (the fifth digit is 0x2F left of the first, not 0x30).
  CHECK(revDigits.size() == 5);
  if (revDigits.size() == 5) {
    const std::int32_t xs[] = {0x22, 0x16, 0xA, -2, -0xD}, digits[] = {5, 4, 3, 2, 1};
    for (std::size_t i = 0; i < 5; ++i) CHECK(revDigits[i].x == xs[i] && revDigits[i].column == digits[i] % 5 && revDigits[i].row == digits[i] / 5);
  }
  // The speed digits are 0xD apart; the hundreds are blank at 0, the tens shown once the hundreds or tens are not zero, the units always.
  CHECK(speedDigits.size() == 2);
  if (speedDigits.size() == 2) CHECK(speedDigits[0].x == 0xD && speedDigits[1].x == 0x1A);
  const auto skipsKindBit = [](const std::vector<draw::Sprite>& list, std::int32_t kind) {
    for (const draw::Sprite& s : list) {
      if (s.index == (kind * 8 | 1)) return false;
    }
    return true;
  };
  // Kind 0x13 does not draw the sprite `kind | 1` with the tachometer but before the pointer's call (`0x2538F0`), once, with the lit panel packets after it.
  const auto layout = layoutHud(hud, 14, kLayoutArt);
  CHECK(layout.ok());
  if (layout.ok()) {
    std::size_t kindBit = 0, pointer = 0, drawn = 0;
    for (std::size_t i = 0; i < layout.value.size(); ++i) {
      if (std::holds_alternative<draw::Pointer>(layout.value[i])) pointer = i;
      if (const auto* s = std::get_if<draw::Sprite>(&layout.value[i]); s != nullptr && s->index == (0x13 * 8 | 1)) {
        kindBit = i;
        ++drawn;
      }
    }
    CHECK(drawn == 1 && kindBit < pointer);
  }
  hud.revs = 0;
  CHECK(spritesOf(hud).size() + 5 == sweep.size());   // no revs, no digits
  // A kind with the plain tachometer draws it after the pointer, with the face.
  hud.kind = 0;
  CHECK(!skipsKindBit(spritesOf(hud), 0));

  // Kind 0x14: the gear is a reel, the column gear + 1 at (gear + 1) * 0xD rows above, and the hundreds and tens are drawn at zero.
  hud = raceFacts();
  hud.kind = 0x14;
  hud.player = 0;
  hud.gear = 2;
  hud.shownSpeed = 0;
  const std::vector<draw::Sprite> reel = spritesOf(hud);
  bool gear = false;
  std::int32_t speedDigitsDrawn = 0;
  for (const draw::Sprite& s : reel) {
    if (s.index == 0x14 * 8 + 5) gear = s.y == -3 * 0xD && s.column == 3 && s.row == 0;
    if (s.index == 0x14 * 8 + 6) ++speedDigitsDrawn;
  }
  CHECK(gear);
  CHECK(speedDigitsDrawn == 3);
}

}  // namespace

// The anchors (hud.md 9.12, Fukami's rule): the tachometer, the position block and the lap rows are the right edge's; the course map, the lap record and total time panels and the signs the
// left's; the message line's text is centred and its two lines stretch.
void theElementsHaveTheirEdges() {
  view::HudFacts hud = raceFacts();
  hud.messageShown = 0x50;
  hud.banner = {4, 0, 0x78 + 0x40};
  const auto layout = layoutHudAnchored(hud, 14, kLayoutArt);
  CHECK(layout.ok() && layout.value.anchors.size() == layout.value.draws.size());
  if (!layout.ok()) return;
  const auto& draws = layout.value.draws;
  const auto& anchors = layout.value.anchors;
  const auto first = [&](auto&& wanted) -> Anchor {
    for (std::size_t i = 0; i < draws.size(); ++i)
      if (wanted(draws[i])) return anchors[i];
    return Anchor::Stretch;   // not found: the checks below name which
  };
  CHECK(first([](const HudDraw& d) { return std::holds_alternative<draw::Pointer>(d); }) == Anchor::Right);
  CHECK(first([](const HudDraw& d) { return std::holds_alternative<draw::Map>(d); }) == Anchor::Left);
  CHECK(first([](const HudDraw& d) { return std::holds_alternative<draw::Box>(d); }) == Anchor::Right);
  CHECK(first([](const HudDraw& d) { return std::holds_alternative<draw::Panel>(d); }) == Anchor::Left);
  CHECK(first([](const HudDraw& d) { return std::holds_alternative<draw::MeshText>(d); }) == Anchor::Centre);
  CHECK(first([](const HudDraw& d) { const auto* s = std::get_if<draw::Stroke>(&d); return s != nullptr && s->y == 0xFC; }) == Anchor::Stretch);   // the message line's lines
  CHECK(first([](const HudDraw& d) { const auto* s = std::get_if<draw::Stroke>(&d); return s != nullptr && s->y == 0x187; }) == Anchor::Left);       // the first-lap sign's rule
  // The time rows: the best lap, the total and the countdown on the left, the lap rows (x 0x1FA) on the right.
  for (std::size_t i = 0; i < draws.size(); ++i) {
    const auto* s = std::get_if<draw::Sprite>(&draws[i]);
    if (s == nullptr || s->index != 0xF1) continue;
    CHECK(anchors[i] == (s->y >= 0x72 && s->y <= 0xBA + 20 && s->x < 0x100 ? Anchor::Left : Anchor::Right));
  }
  const auto flat = layoutHud(hud, 14, kLayoutArt);   // the plain layout is the same calls
  CHECK(flat.ok() && flat.value == draws);
}

std::vector<draw::PosedText> posedTexts(const std::vector<HudDraw>& draws) {
  std::vector<draw::PosedText> out;
  for (const HudDraw& d : draws)
    if (const auto* p = std::get_if<draw::PosedText>(&d)) out.push_back(*p);
  return out;
}

std::vector<draw::Dash> dashes(const std::vector<HudDraw>& draws) {
  std::vector<draw::Dash> out;
  for (const HudDraw& d : draws)
    if (const auto* p = std::get_if<draw::Dash>(&d)) out.push_back(*p);
  return out;
}

// The start countdown (`0x256B88`, hud.md 9.14): the numeral's three layers, the GO's, and the ring's dashes, from the clock alone.
void theCountdownFollowsItsClock() {
  view::HudFacts hud = raceFacts();
  CHECK(posedTexts(layoutHud(hud, 14, kLayoutArt).value).empty() && dashes(layoutHud(hud, 14, kLayoutArt).value).empty());   // no clock: no countdown

  hud.startClock = 50;   // the 3, five ticks into its second; the ring has built up 20 dashes (a dash waits two ticks more than the one before it)
  auto draws = layoutHud(hud, 14, kLayoutArt);
  CHECK(draws.ok());
  const auto numeral = posedTexts(draws.value);
  CHECK(numeral.size() == 3 && numeral[0].text == "3" && numeral[0].slant && !numeral[0].centred && numeral[0].scale == 2.2f);
  CHECK(numeral[0].colour.value == 0x6F && numeral[1].colour.value == 0x6E && numeral[2].colour.value == 0x6D);   // the light layer first, the shadow last
  CHECK(numeral[0].x == 314.0f && numeral[0].y == 220.0f && numeral[1].x == 316.0f && numeral[1].y == 222.0f && numeral[2].x == 322.0f && numeral[2].y == 226.0f);
  CHECK(numeral[0].colour.alpha > 1 && numeral[2].colour.alpha < 0x26 + 1);   // the fade has taken some off the words' 0x80 and the shadow's 0x26
  CHECK(numeral[0].turnY < 0.0f && numeral[0].turnY > -1.5707964f && numeral[0].turnX < 0.0f);   // swinging in: the turns have not yet reached 0
  CHECK(dashes(draws.value).size() == 20 && dashes(draws.value)[0].index == 0 && dashes(draws.value)[19].index == 19 && dashes(draws.value)[0].radius == 80);
  CHECK(draws.value.front() == HudDraw{numeral[0]});   // the countdown is first in the list: the frame handler draws it before the driver, so it ends on top

  hud.startClock = 110;   // the 2 (105 + 5)
  CHECK(posedTexts(layoutHud(hud, 14, kLayoutArt).value)[0].text == "2");
  hud.startClock = 170;   // the 1 stands a little to the left
  const auto one = posedTexts(layoutHud(hud, 14, kLayoutArt).value);
  CHECK(one[0].text == "1" && one[0].x == 310.0f);

  hud.startClock = 3;   // before the first digit's second: every ramp is 0, the light layer has lost 127 of its 128 and the shadow all of its 38; no dash yet
  const auto early = layoutHud(hud, 14, kLayoutArt);
  CHECK(posedTexts(early.value)[0].colour.alpha == 1 && posedTexts(early.value)[2].colour.alpha == 0 && dashes(early.value).empty());

  hud.startClock = 0xD2 + 5;   // GO: centred, flat, three layers; the ring fades and shrinks from 0xAB
  const auto go = layoutHud(hud, 14, kLayoutArt);
  const auto word = posedTexts(go.value);
  CHECK(word.size() == 3 && word[0].text == "   GO" && word[0].centred && !word[0].slant && word[0].x == 321.0f && word[0].scale > 0.0f && word[0].turnY == 0.0f);
  CHECK(dashes(go.value).size() == 25 && dashes(go.value)[0].radius < 80);
  hud.startClock = 0xD2 + 0x19;   // the GO has grown to its size: 10 steps of 0.28
  CHECK(posedTexts(layoutHud(hud, 14, kLayoutArt).value)[0].scale == 10.0f * 0.28f);
  hud.startClock = 0x11A;   // the last tick: both ramps have run, the scale has doubled and the turn is 60 degrees
  const auto last = posedTexts(layoutHud(hud, 14, kLayoutArt).value);
  CHECK(last[0].scale == 20.0f * 0.28f && last[0].turnX > 1.04f && last[0].turnX < 1.05f);

  hud.startClock = 0xAB;   // the first tick of the second branch: all 25 dashes at the full radius, nothing taken yet
  CHECK(dashes(layoutHud(hud, 14, kLayoutArt).value).size() == 25 && dashes(layoutHud(hud, 14, kLayoutArt).value)[24].radius == 80);

  const auto anchored = layoutHudAnchored([&] { auto h = raceFacts(); h.startClock = 50; return h; }(), 14, kLayoutArt);   // every call of the countdown is centred
  CHECK(anchored.ok() && anchored.value.anchors.front() == Anchor::Centre && anchored.value.anchors[22] == Anchor::Centre);
}

// The lap sign's arrow from the ghost to Pac-Man (sprite 0x102): the original writes its width into the sprite table before drawing it (`0x254F84` to `0x254FC0`), the place less 0x25 while the
// ghost slides out (none at all below that), 0xB4 from the hold on, so its tail stays at x 0xD4 + 0x42 - 0x25 and never reaches Pac-Man (0xFA). The PS2 frame of a paused lap sign shows it so.
void theLapSignsArrowEndsShortOfPacMan() {
  const auto arrows = [](const view::HudFacts& hud) {
    std::vector<std::vector<std::int32_t>> out;
    const auto draws = layoutHud(hud, 14, kLayoutArt);
    if (draws.ok())
      for (const draw::Sprite& s : sprites(draws.value))
        if (s.index == 0x102) out.push_back({s.x, s.width});
    return out;
  };
  view::HudFacts hud = raceFacts();
  hud.banner = {0, 59765, 0x80};   // place (0x80 - 0x78) * 5 / 2 = 20: less than 0x25, no arrow
  CHECK(arrows(hud).empty());
  hud.banner = {0, 59765, 0xB8};   // place 160: the arrow is 160 - 0x25 wide, its tail at 0xD4 - 160 + 160 - 0x25
  CHECK((arrows(hud) == std::vector<std::vector<std::int32_t>>{{0xD4 - 160, 160 - 0x25}}));
  hud.banner = {0, 59765, 0xD0};   // the hold (place 0xD9): 0xB4 wide
  CHECK((arrows(hud) == std::vector<std::vector<std::int32_t>>{{0xD4 - 0xD9, 0xB4}}));
  hud.banner = {0, 59765, 0xF0};   // leaving: the same place and width while Pac-Man moves over it
  CHECK((arrows(hud) == std::vector<std::vector<std::int32_t>>{{0xD4 - 0xD9, 0xB4}}));
}

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runHudLayoutUnit() {
  theCountdownFollowsItsClock();
  theElementsHaveTheirEdges();
  theTachometerShowsTheSpeedAndGear();
  theMapMarkersNameTheirCars();
  theFirstLapSignShowsItsTextRuleAndRank();
  theMessageLineFollowsItsClock();
  theSignsAndTheirFallbacks();
  theLapSignsArrowEndsShortOfPacMan();
  thePlaceAndTheCarCount();
  theTimeRowsAreGlyphsOfMilliseconds();
  theSectionRaceShowsTheLapInPlaceOfThePlace();
  theDuelMarksItsRivals();
  theTwoPlayerRaceHasItsRulesTimerPanelAndPlayerRows();
  theLapOnlyRaceStopsAfterTheTachometer();
  whatIsNotLaidOutIsRefused();
  theSweepAndReelKindsAreLaidOutAsTheOriginalDoes();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
