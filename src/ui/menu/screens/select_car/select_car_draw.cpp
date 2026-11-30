// The select car screen's drawing, `0x266F40(param_1 .. param_5)` (docs/behaviour/menus/select_car.md 3): the title in 3D letters, the car's data and the list's neighbours (2D through the kit), the camera of the list and the
// 3D parts as scene requests (the floor's tiles, the platforms, the cars). Mode 1 the list, 2 the colour choice, 3 the gearbox choice. The same function draws the three; the step functions call it last.
#include <bit>

#include "core/rotation.h"
#include "ui/menu/kit/ext/car_scene.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "ui/menu/screens/select_car/select_car_state.h"

namespace kamata::ui::menu::select_car {

namespace {

namespace car = kit::ext::car;
namespace runner = kit::ext::runner;
using kit::ext::u1b::bufferText;
using kit::ext::u1b::FormatArg;
using view::MenuPrimitive;

constexpr std::uint32_t kGp = 0x33A670;   // the global pointer of the game's executable
constexpr std::size_t kWord48 = blockIndex(0x1E30848), kWord4C = blockIndex(0x1E3084C), kWord70 = blockIndex(0x1E30870);
constexpr std::uint32_t kRect = 0x1D6AC50;   // the rectangle block of the stat bars and the list's boxes

// The call sites inside `0x266F40` (the trace's `ra`; those the walk does not reach are the `jal` address plus 8).
constexpr Site kSaveTitle = 0x266FD4, kFadeTitle = 0x267018, kLettersTitle = 0x26706C, kRestoreTitle = 0x267078;
constexpr Site kColourFadeA = 0x2670A4, kColourFadeB = 0x2670C8, kSpriteNameplate = 0x2670EC, kSpriteBar = 0x26710C;
constexpr Site kColour88 = 0x267114, kColour89a = 0x267120, kLineA = 0x267144, kColour89b = 0x26714C, kLineB = 0x267170;
// Mode 1: the car's data.
constexpr Site kSaveCar = 0x2671C8, kGaugeCar = 0x2671F8, kFadeCar = 0x267220, kLettersCar = 0x267264, kRestoreCar = 0x267270;
constexpr Site kTextLength = 0x2672A8, kTextWidth = 0x2672E0, kTextGears = 0x267330, kTextSpeed = 0x267360;
constexpr Site kColourBar1 = 0x267388, kFillBar1 = 0x2673A0, kColourBar2 = 0x2673C8, kFillBar2 = 0x2673E0, kColourBar3 = 0x267408, kFillBar3 = 0x267420;
// The neighbours' names (mode 1): colour, arrow, then the shared text.
constexpr Site kColourPrev = 0x267470, kArrowPrev = 0x267488, kColourNext = 0x2674E8, kArrowNext = 0x267500;
constexpr Site kWidthName = 0x26756C, kColourNameText = 0x267590, kTextName = 0x2675B0, kColourBoxA = 0x2675D8, kFillBoxA = 0x2675F0, kColourBoxB = 0x26761C, kFillBoxB = 0x267634;
// Modes 2 and 3: the class's title, bars, engine label and neighbours.
constexpr Site kSaveClass = 0x267650, kGaugeClass = 0x267680, kFadeClass = 0x2676A0, kLettersClass = 0x2676E4, kRestoreClass = 0x2676F0;
constexpr Site kColourClassBar1 = 0x26771C, kFillClassBar1 = 0x267734, kColourClassBar2 = 0x267758, kFillClassBar2 = 0x267770, kColourClassBar3 = 0x267794, kFillClassBar3 = 0x2677AC;
constexpr Site kColourEngineA = 0x2677E8, kTextEngineA = 0x267800, kColourEngineB = 0x267824, kTextEngineB = 0x26783C;
constexpr Site kColourPrevB = 0x267890, kArrowPrevB = 0x2678A8, kColourNextB = 0x2678E4, kArrowNextB = 0x2678FC;
constexpr Site kWidthNameB = 0x26793C, kColourNameTextB = 0x267960, kTextNameB = 0x26797C, kColourBoxAB = 0x2679A4, kFillBoxAB = 0x2679BC, kColourBoxBB = 0x2679E8, kFillBoxBB = 0x267A00;
// The camera's gauges.
constexpr Site kGaugeRise = 0x267A50, kGaugeTurn = 0x267A70, kGaugeBack = 0x267A88, kGaugeRise2 = 0x267AF4, kGaugeBack2 = 0x267B0C, kGaugeSlow = 0x267B24;
constexpr Site kFadeIn = 0x2681A4, kPlatformColour = 0x266A50;
// The gearbox choice's two letters.
constexpr Site kSaveGear = 0x2686C4, kGaugeGearA = 0x268714, kFadeGearA = 0x26872C, kGaugeGearB = 0x26877C, kFadeGearB = 0x268794, kLettersGear = 0x2687A8, kRestoreGear = 0x2687B4;
// The engine page `0x268BD8`.
constexpr Site kEngineLetters = 0x268D68, kEngineLettersBig = 0x268D94, kEngineColourA = 0x268DB8, kEngineColourB = 0x268DC8, kEngineLine = 0x268DEC;
constexpr Site kEngineExtraA = 0x268E20, kEngineExtraB = 0x268E2C, kEngineExtra = 0x268E48, kEnginePlusA = 0x268E58, kEnginePlusB = 0x268E64, kEnginePlus = 0x268E80;
constexpr Site kEngineClassStandard = 0x268E94, kEngineTextStandard = 0x268EAC, kEngineClassExtra = 0x268ED4, kEngineTextExtra = 0x268EEC, kEngineClassOval = 0x268F18, kEngineTextOval = 0x268F30;
constexpr Site kEngineLabelA = 0x268F44, kEngineLabelB = 0x268F50, kEngineLabel = 0x268F6C, kEngineClassSpecial = 0x268F80, kEngineTextSpecial = 0x268F98, kEngineSpecialA = 0x268FA8, kEngineSpecialB = 0x268FB4,
               kEngineSpecial = 0x268FD0;
constexpr Site kEngineGearHeadA = 0x268FE0, kEngineGearHeadB = 0x268FF4, kEngineGearHead = 0x269018, kEngineGearA = 0x269050, kEngineGearB = 0x26905C, kEngineGear = 0x269078;
constexpr Site kEngineOkColour = 0x269080, kEngineOkSprite = 0x2690A0, kEngineOkLetters = 0x2690E4, kEngineGauge = 0x2690F4, kEngineState = 0x269460;
constexpr Site kSiteEngineCamera = 0x269220, kSiteEnginePlatform = 0x269268, kSiteEngineCar = 0x2692DC;
// The scene requests' places (the calls of the unlogged 3D drawing: `0x2CA220` of the camera, `0x2669F0`, `0x201540`, `0x266730`, `0x266E00`, `0x258CD8`).
constexpr Site kSiteCamera = 0x2680C8, kSitePlatform = 0x26825C, kSiteListCar = 0x26846C, kSiteReflection = 0x2684A8, kSiteChoice = 0x268868, kSiteTile = 0x268AE4;
// The requests Kamata adds (`CarListSet`, `CarPaint`, `CarEngineSet`: no call of the game's): the site is 0, never a return address.
using kit::ext::runner::kSiteAddition;
// The floor.
constexpr Site kStateOn = 0x2688DC, kSaveRoad = 0x2689F8, kSaveCurb = 0x268A18, kFadeRoad = 0x268A90, kFadeCurb = 0x268AC0, kRestoreRoad = 0x268B00, kRestoreCurb = 0x268B20, kStateOff = 0x268B64;

float gp(MenuKit& kit, std::uint32_t low16) { return kit.exeReal(kGp + static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(low16)))); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
float real(std::uint32_t w) { return car::real(w); }
std::uint32_t bits(float f) { return car::bits(f); }
std::uint32_t exeRef(std::uint32_t address) { return view::text_ref::exe(address); }

// `0x2D6430(0x1E2F550, format, args ...)`: the text of the game's shared buffer, a record of the frame's text pool.
std::uint32_t formatted(MenuKit& kit, std::uint32_t format, std::initializer_list<FormatArg> args = {}) { return bufferText(kit.context().frame, format, args); }

// `0x2D2C40`'s low byte as the colour fades take it.
int fadeStep(float value) { return static_cast<int>(value) & 0xFF; }

// The three bars (the car's speed, power and handling; each of `byte * 10` wide) and their colours, at the sites of the mode's code.
void statBars(MenuKit& kit, std::uint32_t row, const Site (&colours)[3], const Site (&fills)[3]) {
  const int ids[3] = {0x54, 0x55, 0x56};
  const int ys[3] = {300, 0x138, 0x144};
  for (int i = 0; i < 3; ++i) {
    const int width = asInt(kit.exeByte(0x304DB2 + row * 0x2E + static_cast<std::uint32_t>(i))) * 10;
    const std::uint32_t colour = kit.colour(colours[i], ids[i]);
    kit.fill(fills[i], kRect, 0x78, ys[i], width, 6, colour, 0xFFFFFF, 1);
  }
}

// The neighbours' name boxes (the two lines at the right: the next car and the previous one, drawn with their arrows by the caller).
void nameBox(MenuKit& kit, int line, std::uint32_t text, Site widthSite, Site colourText, Site textSite, Site colourA, Site fillA, Site colourB, Site fillB) {
  const int width = kit.textWidth(widthSite, 5, text);
  const int y = line * 0x14;
  const std::uint32_t c = kit.colour(colourText, 0xF6);
  kit.text(textSite, 5, 0x224 - width / 2, y + 0x18, text, c);
  const std::uint32_t boxA = kit.colour(colourA, 0xF3);
  kit.fill(fillA, kRect, 0x1E2, y + 0x16, 0x80, 0xE, boxA, 0xFFFFFF, 1);
  const std::uint32_t boxB = kit.colour(colourB, 0xF6);
  kit.fill(fillB, kRect, 0x1E0 - line * 0x14, y + 0x14, 0x98, 0x12, boxB, 0xFFFFFF, 1);
}

// The shared header of the list's first 270 ticks and the first 0x10E: the title, in 3D letters, fading with the counter.
void titleLetters(MenuKit& kit, std::uint32_t counter) {
  int step;
  if (asInt(counter) < 0x20) step = static_cast<std::int8_t>(0x7F - static_cast<int>(counter) * 4);
  else if (asInt(counter) < 0xEF) step = 0;
  else step = static_cast<std::int8_t>((static_cast<int>(counter) - 0xEF) * 4);
  kit.colourSave(kSaveTitle, 0, 0xF3);
  kit.colourFade(kFadeTitle, 0xF3, step);
  letters3d(kit, kLettersTitle, exeRef(0x32C4B0), 0xB300, 334.0f, 204.0f, gp(kit, 0x8EDC), true);
  kit.colourRestore(kRestoreTitle, 0, 0xF3);
}

// The camera of the list and its eased place (`0x266F40` from the check of the counter 0x5A to the end of the car's pose), returns false when the function ends there (counter below 0x5A).
bool cameraStep(MenuKit& kit, CarState& s, std::uint32_t counter, int p2, int p5, int selection) {
  std::uint32_t& w870 = kit.word(kWord70);
  const std::uint32_t sub = kit.word(word::kSubMode);
  if (asInt(counter) < 0x5A) {
    w870 = 0;
    s.smooth = s.cameraZ;
    return false;
  }
  const MenuPad& pad = kit.pads().pad[0];
  const std::uint32_t held = pad.held;
  const bool analog = pad.mode == 5;
  float w48 = real(kit.word(kWord48)), w4c = real(kit.word(kWord4C));
  bool analogTail = false;   // the analog branches fall through to the stick's check at the end; the others jump past it
  if (asInt(counter) < 0xB4) {
    const float rise = kit.gauge(kGaugeRise, asInt(counter) - 0x5A, 0x46, 0x56);
    w48 = rise - gp(kit, 0x8EE8);
    const float turn = kit.gauge(kGaugeTurn, asInt(counter) - 0x5A, 0x46, 0x3D22);
    const float back = kit.gauge(kGaugeBack, asInt(counter) - 0xA0, 0x14, 300);
    s.cameraYaw = bits(gp(kit, 0x8EF4));
    w4c = (turn / gp(kit, 0x8EEC) - gp(kit, 0x8EF0)) - back / gp(kit, 0x8EEC);
  } else if (counter - 0x10E < 0x21C && w870 == 0) {
    const float turn = kit.gauge(kGaugeRise2, asInt(counter) - 0x5A, 0x5A, 0x3D22);
    const float back = kit.gauge(kGaugeBack2, asInt(counter) - 0xA0, 0x14, 300);
    const float slow = kit.gauge(kGaugeSlow, asInt(counter) - 0x10E, 0x21C, 0xD2);
    w4c = ((turn / gp(kit, 0x8EF8) - gp(kit, 0x8EFC)) - back / gp(kit, 0x8EF8)) - slow / 1000.0f;
    if (!analog) {
      if ((held & 4) != 0 || (held & 1) != 0 || (held & 10) != 0) w870 = 1;
      if ((held & 4) != 0) w48 = w48 < gp(kit, 0x8F20) ? w48 + gp(kit, 0x8F24) : w48 + 0.0f;
      if ((held & 1) != 0) w48 = gp(kit, 0x8F28) < w48 ? w48 - gp(kit, 0x8F2C) : w48 - 0.0f;
      if ((held & 8) != 0) w4c = gp(kit, 0x8F30) < w4c ? w4c - gp(kit, 0x8F34) : w4c - 0.0f;
      if ((held & 2) != 0) w4c = w4c < gp(kit, 0x8F68) ? w4c + gp(kit, 0x8F6C) : w4c + 0.0f;
    } else {
      analogTail = true;
      if ((held & 4) != 0 || pad.stick < 0x40 || (held & 8) != 0 || 0xC4 < pad.stick) w870 = 1;
      if ((held & 4) != 0) w48 = w48 < gp(kit, 0x8F00) ? w48 + gp(kit, 0x8F04) : w48 + 0.0f;
      if ((held & 8) != 0) w48 = gp(kit, 0x8F08) < w48 ? w48 - gp(kit, 0x8F0C) : w48 - 0.0f;
      if (0xA0 < pad.stick) w4c = w4c < gp(kit, 0x8F10) ? w4c + gp(kit, 0x8F14) : w4c + 0.0f;
    }
  } else if (!(asInt(counter) < 0x32A && kit.word(kWord70) != 1)) {
    if (!analog) {
      if ((held & 4) != 0) w48 = w48 < gp(kit, 0x8F50) ? w48 + gp(kit, 0x8F54) : w48 + 0.0f;
      if ((held & 1) != 0) w48 = gp(kit, 0x8F58) < w48 ? w48 - gp(kit, 0x8F5C) : w48 - 0.0f;
      if ((held & 8) != 0) w4c = gp(kit, 0x8F60) < w4c ? w4c - gp(kit, 0x8F64) : w4c - 0.0f;
      if ((held & 2) != 0) w4c = w4c < gp(kit, 0x8F68) ? w4c + gp(kit, 0x8F6C) : w4c + 0.0f;
    } else {
      analogTail = true;
      if ((held & 4) != 0) w48 = w48 < gp(kit, 0x8F38) ? w48 + gp(kit, 0x8F3C) : w48 + 0.0f;
      if ((held & 8) != 0) w48 = gp(kit, 0x8F40) < w48 ? w48 - gp(kit, 0x8F44) : w48 - 0.0f;
      if (0xA0 < pad.stick) w4c = w4c < gp(kit, 0x8F48) ? w4c + gp(kit, 0x8F4C) : w4c + 0.0f;
    }
  }
  if (analogTail && pad.stick < 0x60) w4c = gp(kit, 0x8F18) < w4c ? w4c - gp(kit, 0x8F1C) : w4c - 0.0f;

  if (asInt(counter) > 0x10D) {
    float yaw = (static_cast<float>(asInt(counter) - 0x10E) / 3.0f) * gp(kit, 0x8F70) + gp(kit, 0x8F74);
    while (gp(kit, 0x8F78) < yaw) yaw = yaw - gp(kit, 0x8F7C);
    s.cameraYaw = bits(yaw);
  }
  kit.word(kWord48) = bits(w48);
  kit.word(kWord4C) = bits(w4c);

  // The camera's position: (0, -8, w48 + c) turned by the pitch about x and the yaw about y; its z adds the eased place along the list.
  const float pitch = w4c + 0.0f;
  core::Mat4 turn = core::rotateRows(core::rotationX(pitch), core::identity());
  turn = core::rotateRows(core::rotationY(real(s.cameraYaw)), turn);
  const core::Vec4 eye = core::transform(turn, core::Vec4{0.0f, -8.0f, w48 + gp(kit, 0x8F80), 1.0f});
  const float fifteen = sub == 0 ? 20.0f : 8.0f;
  int place = selection;
  if (p5 != 1) place = selection + p2 - 2;
  float smooth = real(s.smooth);
  smooth = smooth + ((static_cast<float>(place) * 200.0f + -1800.0f) - smooth) / fifteen;
  s.smooth = bits(smooth);
  s.cameraZ = bits(smooth + eye.z);
  runner::sceneWords(kit, car::kSceneCamera, kSiteCamera, {s.cameraYaw, bits(pitch), bits(eye.x), bits(eye.y), s.cameraZ, counter});
  return true;
}

// The 2D part of the header and the list for modes 2 and 3 (the class's data), mode 1 (the car's data) is in `carData`.
void carData(MenuKit& kit, std::uint32_t colour, std::uint32_t counter, int model, int cls) {
  using Arg = FormatArg;
  const std::uint32_t nameAddress = 0x304B90 + asWord(model) * 0x18;
  kit.colourSave(kSaveCar, 0, 0xF3);
  const float fade = kit.gauge(kGaugeCar, asInt(counter) - 0x10E, 0x40, 0x7F);
  kit.colourFade(kFadeCar, 0xF3, fadeStep(127.0f - fade));
  letters3d(kit, kLettersCar, exeRef(nameAddress), 0xB300, 200.0f, 50.0f, gp(kit, 0x8EE0));
  kit.colourRestore(kRestoreCar, 0, 0xF3);
  kit.text(kTextLength, 5, 0xB4, 0x3C, formatted(kit, 0x32C4E0, {Arg::number(asInt(kit.exeHalf(nameAddress + 0x10)))}), colour);
  kit.text(kTextWidth, 5, 0xBD, 0x46, formatted(kit, 0x32C4F8, {Arg::number(asInt(kit.exeHalf(nameAddress + 0x12)))}), colour);
  const std::uint32_t row = asWord(cls) * 0x2E;
  static constexpr int kGearsOfCode[7] = {4, 5, 6, 7, 3, 1, 2};
  const int code = static_cast<std::int8_t>(kit.exeByte(0x304DAC + row));
  kit.text(kTextGears, 5, 0xC2, 0x50, formatted(kit, 0x32C510, {Arg::number(kGearsOfCode[code < 0 || code > 6 ? 0 : code])}), colour);
  kit.text(kTextSpeed, 5, 0xE9, 0x5A, formatted(kit, 0x32C528, {Arg::number(asInt(kit.exeHalf(0x304DB0 + row)))}), colour);
  static constexpr Site kColours[3] = {kColourBar1, kColourBar2, kColourBar3};
  static constexpr Site kFills[3] = {kFillBar1, kFillBar2, kFillBar3};
  statBars(kit, asWord(cls), kColours, kFills);
}

// The class's data of the colour and the gearbox choices (modes 2 and 3): the class's name in 3D letters, its three bars, the engine label and the neighbouring classes' names.
void classData(MenuKit& kit, std::uint32_t counter, int cls, int count, int selection) {
  using Arg = FormatArg;
  const std::uint32_t row = asWord(cls) * 0x2E;
  kit.colourSave(kSaveClass, 0, 0xF3);
  const float fade = kit.gauge(kGaugeClass, asInt(counter) - 0x10E, 0x40, 0x7F);
  kit.colourFade(kFadeClass, 0xF3, fadeStep(127.0f - fade));
  letters3d(kit, kLettersClass, exeRef(0x304D89 + row), 0xB300, 200.0f, 50.0f, gp(kit, 0x8EE4));
  kit.colourRestore(kRestoreClass, 0, 0xF3);
  static constexpr Site kColours[3] = {kColourClassBar1, kColourClassBar2, kColourClassBar3};
  static constexpr Site kFills[3] = {kFillClassBar1, kFillClassBar2, kFillClassBar3};
  statBars(kit, asWord(cls), kColours, kFills);
  if (cls < 6 || cls < 0xC) {
    const std::uint32_t c = kit.colour(kColourEngineA, 0xFC);
    kit.text(kTextEngineA, 7, 0xB4, 0x3C, exeRef(cls < 6 ? 0x32C540 : 0x32C550), c);
  } else if (cls < 0x12) {
    const std::uint32_t c = kit.colour(kColourEngineB, 0xFC);
    kit.text(kTextEngineB, 7, 0xB4, 0x3C, exeRef(0x32C560), c);
  }
  if (count > 1) {
    const bool first = cls < 0xC;
    for (int line = 0; line < 2; ++line) {
      std::uint32_t text;
      if (line != 1 || first) {
        if (line == 0 && first) {
          const std::uint32_t c = kit.colour(kColourNextB, 0xF3);
          arrow(kit, kArrowNextB, 0x267, 0x1C, 7, 3, c);
          text = formatted(kit, 0x333EE0, {Arg::text(exeRef(0x304E9D + row))});
        } else {
          text = formatted(kit, 0x333EE8);
        }
      } else {
        const std::uint32_t c = kit.colour(kColourPrevB, 0xF3);
        arrow(kit, kArrowPrevB, 0x1DB, 0x30, 7, 2, c);
        text = formatted(kit, 0x333EE0, {Arg::text(exeRef(0x304C75 + row))});
      }
      nameBox(kit, line, text, kWidthNameB, kColourNameTextB, kTextNameB, kColourBoxAB, kFillBoxAB, kColourBoxBB, kFillBoxBB);
    }
  }
  (void)selection;
}

// The gearbox choice's two letters, AT and MT, in 3D, the chosen one lit. They fade, draw with and restore the colour words `id + 0x40` (0x130 and 0x13B), past the table's 256 entries: each tick's restore
// leaves entry `id`'s word there for the next tick's draw (the kit keeps those words, view::menu_colour; playtest 3.1).
void gearLetters(MenuKit& kit, CarState& s) {
  const int chosen = asInt(s.paint[2]);
  s.gearPulse += chosen == 0 ? -(s.gearPulse != 0 ? 1 : 0) : (s.gearPulse != 0xF ? 1 : 0);
  for (int i = 0; i < 2; ++i) {
    const int id = chosen == i ? 0xF0 : 0xFB;
    kit.colourSave(kSaveGear, 0, id);
    std::uint32_t text;
    float x, y;
    if (i == 0) {
      text = formatted(kit, 0x333EF8);
      x = 434.0f;
      y = 167.0f;
      kit.colourFade(kFadeGearA, id + 0x40, fadeStep(kit.gauge(kGaugeGearA, s.gearPulse, 0x10, 0x50)));
    } else {
      text = formatted(kit, 0x333F00);
      x = gp(kit, 0x8F90);
      y = 233.0f;
      kit.colourFade(kFadeGearB, id + 0x40, fadeStep(kit.gauge(kGaugeGearB, 0x10 - s.gearPulse, 0x10, 0x50)));
    }
    letters3d(kit, kLettersGear, text, asWord(id) << 8, x, y, 1.25f);
    kit.colourRestore(kRestoreGear, 0, id + 0x40);
  }
}

// The cars of the list: those near the camera, a platform and the car on it (and its reflection), as requests.
void listCars(MenuKit& kit, CarState& s, const int* listA, int count, int selection) {
  const float yaw = real(s.cameraYaw), cz = real(s.cameraZ);
  for (int i = 0; i < count; ++i) {
    const float place = static_cast<float>(i) * 200.0f + -1800.0f;
    const bool visible = i == selection ||
                         ((-1.0f < yaw || yaw < -2.0f) && (yaw < 1.0f || 2.0f < yaw) && (cz <= place || yaw < -1.0f || 1.0f < yaw) && (place <= cz || (yaw < 2.0f && -2.0f < yaw)));
    if (!visible) continue;
    if (static_cast<std::uint32_t>(selection - i + 2) < 5)
      runner::sceneWords(kit, car::kSceneListCar, kSiteListCar, {asWord(i), bits(place), i == selection ? 0u : 0xFFFFFFFFu, 0, bits(gp(kit, 0x8F88)), bits(gp(kit, 0x8F8C)), asWord(listA[i])});
    if (static_cast<std::uint32_t>(selection - i + 1) < 3)
      runner::sceneWords(kit, car::kSceneListCar, kSiteReflection, {asWord(i), bits(place), i == selection ? 0u : 0xFFFFFFFFu, 1, bits(gp(kit, 0x8F88)), bits(gp(kit, 0x8F8C)), asWord(listA[i])});
  }
}

// The cars of the colour and the gearbox choices: one car a colour (or two engines of the class), placed along the list.
void choiceCars(MenuKit& kit, int p2, int p3, int count, int mode) {
  const bool extra = p3 > 0xB;
  int engine = p3 - 6;
  for (int i = 0; i < count; ++i) {
    const float z = static_cast<float>(i + p2 - 2) * 200.0f + -1800.0f;
    runner::sceneWords(kit, car::kSceneChoiceCar, kSiteChoice, {asWord(i), asWord(p2), asWord(p3), asWord(count == 2 && extra ? engine : engine + 6), asWord(mode), bits(z)});
    engine += 6;
  }
}

// The floor: 15 tiles a tick, each drawn through the colour entries it lowers with its distance from the camera.
void floorTiles(MenuKit& kit, CarState& s) {
  const float yaw = real(s.cameraYaw), cz = real(s.cameraZ);
  kit.drawState(kStateOn, {1, 6, 0x40, 1, 0, 0, 1, 2});
  for (int i = 0; i < select_car::kFloorTilesPerTick; ++i) {
    const float z = static_cast<float>((i + static_cast<int>(cz) / 0x96) * 0x96 - 0x41A);
    if (!((cz <= z || yaw < -1.0f || 1.0f < yaw) && (z <= cz || (yaw < 2.0f && -2.0f < yaw)))) continue;
    for (int j = 0; j < 4; ++j) kit.colourSave(kSaveRoad, j, 0xC + j);
    for (int j = 0; j < 7; ++j) kit.colourSave(kSaveCurb, 4 + j, 0x20 + j);
    int distance = static_cast<int>((z - cz) / gp(kit, 0x8FA0));
    if (distance < 0) distance = -distance;
    if (distance < 0x80) {
      for (int j = 0; j < 4; ++j) kit.colourFade(kFadeRoad, 0xC + j, distance / 2);
      for (int j = 0; j < 7; ++j) kit.colourFade(kFadeCurb, 0x20 + j, distance / 2);
      runner::sceneWords(kit, car::kSceneFloorTile, kSiteTile, {asWord(i), bits(z), asWord(distance / 2), 0});
      for (int j = 0; j < 4; ++j) kit.colourRestore(kRestoreRoad, j, 0xC + j);
      for (int j = 0; j < 7; ++j) kit.colourRestore(kRestoreCurb, 4 + j, 0x20 + j);
    }
  }
  kit.drawState(kStateOff, {1, 1, 0, 1, 0, 0, 0, 2});
}

// From the camera's end to the floor: the fade in, the platforms, the pulse, the cars and the floor.
void scene(MenuKit& kit, CarState& s, const int* listA, int p2, int p3, int count, int mode, int selection) {
  std::uint32_t& sub = kit.word(word::kSubMode);
  if (sub == 0xFFFFFFFFu && kit.fadeInStep(kFadeIn) == 1) sub = 1;
  for (int i = 0; i < count; ++i) {
    if (static_cast<std::uint32_t>(selection - i + 2) >= 5) continue;
    const int place = mode == 1 ? i : i + p2 - 2;
    kit.colour(kPlatformColour, 0x75);
    runner::sceneWords(kit, car::kScenePlatform, kSitePlatform, {asWord(i), bits(static_cast<float>(place) * 200.0f + -1800.0f), bits(gp(kit, 0x8F84)), asWord(selection)});
  }
  if (sub == 0 && car::pulseFade(kit, s.pulse, s.pulseFalling)) sub = 1;
  if (mode == 1) {
    listCars(kit, s, listA, count, selection);
  } else {
    if (mode == 3) gearLetters(kit, s);
    choiceCars(kit, p2, p3, count, mode);
  }
  floorTiles(kit, s);
}

// `0x2596B8(name, 0)`: the half width of a name in the 3D letters' own advance, negated (the loop starts at the second character and runs through the terminator).
float nameHalfWidth(MenuKit& kit, std::uint32_t address, float scale) {
  const KitTables& tables = kit.context().tables;
  float sum = 0.0f;
  std::uint32_t at = 0;
  while (true) {
    ++at;
    const std::uint32_t c = at < 0x18 ? kit.exeByte(address + at) : 0;
    sum = sum + (tables.profileAdvance[static_cast<std::uint8_t>(c - 0x21)] + 90.0f) * scale * 0.0625f;
    if (c == 0) break;
  }
  return -sum * 0.5f;
}

}  // namespace

void planRequests(MenuKit& kit, const CarState& s, const int* listA, int countA, const int* engines, int engineCount) {
  // K8 R1 (D1460): the cars the host loads for the list (an addition to the requests, no call of the game's).
  std::uint32_t words[8] = {asWord(countA), s.course};
  const int most = static_cast<int>(view::car_set_word::kMost);
  for (int i = 0; i < countA && i < most; ++i) words[view::car_set_word::kFirstRow + static_cast<std::size_t>(i)] = asWord(listA[i]);
  if (countA > most) words[view::car_set_word::kCount] = asWord(most);
  runner::sceneWords(kit, car::kSceneListSet, kSiteAddition, {words[0], words[1], words[2], words[3], words[4], words[5], words[6], words[7]});
  runner::teamPaint(kit, kSiteAddition);   // the paint of the list's cars: the player's team colours
  // Playtest 2.4: the engines of case 4's loads, so that the host's set holds them before the colour page shows one.
  const int mostEngines = static_cast<int>(view::car_engine_set_word::kMost);
  std::uint32_t e[1 + view::car_engine_set_word::kMost] = {asWord(engineCount < mostEngines ? engineCount : mostEngines)};
  for (int i = 0; i < engineCount && i < mostEngines; ++i) e[view::car_engine_set_word::kFirst + static_cast<std::size_t>(i)] = asWord(engines[i]);
  runner::sceneWords(kit, car::kSceneEngineSet, kSiteAddition, {e[0], e[1], e[2], e[3], e[4], e[5], e[6]});
}

void drawEnginePage(MenuKit& kit, CarState& s, int place, int model, int cls, int gear) {
  const std::uint32_t nameAddress = 0x304B90 + asWord(model) * 0x18;
  std::uint32_t& counter = kit.word(word::kCounter);
  counter += 1;
  letters3d(kit, kEngineLetters, exeRef(nameAddress), 0xB300, 40.0f, 63.0f, gp(kit, 0x8FA4));
  letters3d(kit, kEngineLettersBig, exeRef(nameAddress), 0xB600, 42.0f, 65.0f, gp(kit, 0x8FA4));
  const int width = static_cast<int>(nameHalfWidth(kit, nameAddress, gp(kit, 0x8FA4)));   // the letters' scale is the cursor's z, which the page set from this constant
  const std::uint32_t c1 = kit.colour(kEngineColourA, 0xF3);
  const std::uint32_t c2 = kit.colour(kEngineColourB, 0xF6);
  gradientLine(kit, kEngineLine, 0x1C, 0x41, width * -2 + 0x80, 0x41, c1, c2, 0xFFFFFF);
  if (model < 0xC && (model / 2) * 2 == model - 1) {
    const std::uint32_t a = kit.colour(kEngineExtraA, 0xFC);
    const std::uint32_t b = kit.colour(kEngineExtraB, 0xF6);
    kit.textShadow(kEngineExtra, 1, width * -2 + 10, 0x46, exeRef(0x333F08), a, b);
  }
  {
    const std::uint32_t a = kit.colour(kEnginePlusA, 0xFB);
    const std::uint32_t b = kit.colour(kEnginePlusB, 0xF6);
    kit.textShadow(kEnginePlus, 1, 0x28, 0x4E, exeRef(0x333F10), a, b);
  }
  std::uint32_t label = 0;
  if (cls < 6) {
    kit.text(kEngineTextStandard, 1, 0x20, 0x62, exeRef(0x32C620), kit.colour(kEngineClassStandard, 0xF8));
    label = 0x32C540;
  } else if (cls < 0xC) {
    kit.text(kEngineTextExtra, 1, 0x20, 0x62, exeRef(0x333F18), kit.colour(kEngineClassExtra, 0xF8));
    label = 0x32C550;
  } else if (cls > 0x11) {
    kit.text(kEngineTextSpecial, 1, 0x20, 0x62, exeRef(0x333F28), kit.colour(kEngineClassSpecial, 0xF8));
    const std::uint32_t a = kit.colour(kEngineSpecialA, 0xFB);
    const std::uint32_t b = kit.colour(kEngineSpecialB, 0xF6);
    kit.textShadow(kEngineSpecial, 1, 0x20, 0x62, exeRef(0x32C630), a, b);
  } else {
    kit.text(kEngineTextOval, 1, 0x20, 0x62, exeRef(0x333F20), kit.colour(kEngineClassOval, 0xF8));
    label = 0x32C560;
  }
  if (label != 0) {
    const std::uint32_t a = kit.colour(kEngineLabelA, 0xFB);
    const std::uint32_t b = kit.colour(kEngineLabelB, 0xF6);
    kit.textShadow(kEngineLabel, 1, 0x20, 0x62, exeRef(label), a, b);
  }
  {
    const std::uint32_t a = kit.colour(kEngineGearHeadA, 0xFB);
    const std::uint32_t b = kit.colour(kEngineGearHeadB, 0xF6);
    kit.textShadow(kEngineGearHead, 0, 0x20, 0x86, exeRef(0x32C640), a, b);
  }
  const int row = static_cast<std::int8_t>(kit.exeByte(0x304DAC + asWord(cls) * 0x2E)) * 2 + gear;
  {
    const std::uint32_t a = kit.colour(kEngineGearA, 0xFA);
    const std::uint32_t b = kit.colour(kEngineGearB, 0xF6);
    kit.textShadow(kEngineGear, 0, 0xDE, 0x86, view::text_ref::stackCopy(0x32C590 + asWord(row) * 12), a, b);
  }
  kit.sprite(kEngineOkSprite, 0x6E, 0x1B3, 0x47, 0xFFFFFF, 1, kit.colour(kEngineOkColour, 0xFB));
  letters3d(kit, kEngineOkLetters, formatted(kit, 0x333F30), 0xB000, 480.0f, 126.0f, 1.25f);
  // The camera: a fixed pitch and a yaw that turns with the counter; the car stands at z = -1800.
  const float lift = kit.gauge(kEngineGauge, asInt(kit.word(word::kTimer18)), 0x78, 0x96) - 32.0f;
  float yaw = (static_cast<float>(asInt(counter) - 0x10E) / 3.0f) * gp(kit, 0x8FA8) + gp(kit, 0x8FAC);
  while (gp(kit, 0x8FB0) < yaw) yaw = yaw - gp(kit, 0x8FB8);
  const float pitch = gp(kit, 0x8FB4);
  core::Mat4 turn = core::rotateRows(core::rotationX(pitch), core::identity());
  turn = core::rotateRows(core::rotationY(yaw), turn);
  const core::Vec4 eye = core::transform(turn, core::Vec4{0.0f, -8.0f, lift + gp(kit, 0x8FBC), 1.0f});
  s.cameraYaw = bits(yaw);
  s.cameraZ = bits(eye.z - 1800.0f);
  runner::sceneWords(kit, car::kSceneCamera, kSiteEngineCamera, {s.cameraYaw, bits(pitch), bits(eye.x), bits(eye.y), s.cameraZ, counter});
  kit.colour(kPlatformColour, 0x75);
  runner::sceneWords(kit, car::kScenePlatform, kSiteEnginePlatform, {asWord(place), bits(-1800.0f), bits(gp(kit, 0x8FC0)), asWord(place)});
  runner::sceneWords(kit, car::kSceneEngine, kSiteEngineCar, {asWord(model), asWord(cls), asWord(asInt(counter)), asWord(gear), bits(gp(kit, 0x8FC4)), bits(gp(kit, 0x8FC8))});
  kit.drawState(kEngineState, {1, 6, 0x40, 1, 0, 0, 1, 2});
}

void drawCarScreen(MenuKit& kit, CarState& s, const int* listA, int p1, int p2, int p3, int p4, int mode) {
  using Arg = FormatArg;
  std::uint32_t& counter = kit.word(word::kCounter);
  counter += 1;
  const int selection = asInt(kit.word(word::kSelH));
  const int count = p4;
  if (counter < 0x10E) titleLetters(kit, counter);
  if (counter > 0x10D) {
    std::uint32_t colour;
    if (counter < 0x14E) colour = (counter - 0x10E) * 0x2000000u + kit.colour(kColourFadeA, 0xFB) + 0x80000000u;
    else colour = kit.colour(kColourFadeB, 0xFB);
    kit.sprite(kSpriteNameplate, p1 + 0x11, -10, 6, 0xFFFFFF, 1, colour);
    kit.sprite(kSpriteBar, 0x1D, 0, 0, 0xFFFFFF, 1, colour);
    const std::uint32_t c88 = kit.colour(kColour88, 0x88);
    const std::uint32_t c89 = kit.colour(kColour89a, 0x89);
    gradientLine(kit, kLineA, 0xB4, 0x38, 0x140, 0x38, c88, c89, 0xFFFFFF);
    const std::uint32_t c89b = kit.colour(kColour89b, 0x89);
    gradientLine(kit, kLineB, 0x140, 0x38, 500, 0x38, c89b, 0, 0xFFFFFF);
    if (mode == 1) {
      carData(kit, colour, counter, p2, p3);
      if (count > 1) {
        for (int line = 0; line < 2; ++line) {
          std::uint32_t text;
          auto nameOf = [&](int place) {
            const std::uint32_t model = kit.exeHalf(0x304A48 + asWord(listA[place]) * 12u);
            return formatted(kit, 0x333EE0, {Arg::text(exeRef(0x304B90 + model * 0x18))});
          };
          if (line == 1 && selection > 0) {
            const std::uint32_t c = kit.colour(kColourPrev, 0xF3);
            arrow(kit, kArrowPrev, 0x1DB, 0x30, 7, 2, c);
            text = nameOf(selection - 1);
          } else if (line == 0 && selection < count - 1) {
            const std::uint32_t c = kit.colour(kColourNext, 0xF3);
            arrow(kit, kArrowNext, 0x267, 0x1C, 7, 3, c);
            text = nameOf(selection + 1);
          } else {
            text = formatted(kit, 0x333EE8);
          }
          nameBox(kit, line, text, kWidthName, kColourNameText, kTextName, kColourBoxA, kFillBoxA, kColourBoxB, kFillBoxB);
        }
      }
    } else {
      classData(kit, counter, p3, count, selection);
    }
  }
  if (!cameraStep(kit, s, counter, p2, mode, selection)) return;
  scene(kit, s, listA, p2, p3, count, mode, selection);
}

}  // namespace kamata::ui::menu::select_car
