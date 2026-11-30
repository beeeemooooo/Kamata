// The factory's car page's drawings (docs/behaviour/menus/factory.md section 4): the preview `0x28D288` (the sub-page's title and items with the cursor, the car, the dark band and the scan lines), the
// swatch list `0x28C110`, the RGB editor `0x28C4E0`, the palette `0x28CB98` and the colour sets' preview `0x28BFB8`. Every text is the executable's: the item lists are its tables of fifteen-byte entries (the
// game copies them onto its stack and formats each with "%s"). Sites are the return addresses of the original's calls (jal address plus 8; walk W5e).
#include <bit>
#include <optional>

#include "core/rotation.h"

#include "ui/menu/kit/ext/car_table.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/runner_draw.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/factory/factory_car_parts.h"
#include "view/menu_scene_kinds.h"

namespace kamata::ui::menu::factory::car {

namespace {

using kit::ext::u1b::bufferText;
using kit::ext::u1b::FormatArg;

// ---- 0x28D288 ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kTitleWidth = 0x28D950, kTitleColourA = 0x28D96C, kTitleColourB = 0x28D978, kTitle = 0x28D994;
constexpr Site kTitleWidthVariant = 0x28D9B0, kTitleColourVariantA = 0x28D9CC, kTitleColourVariantB = 0x28D9D8, kTitleVariant = 0x28D9F4;   // the variant's page has its own copy of the code
constexpr Site kItemDimA = 0x28DA58, kItemDimB = 0x28DA64, kItemDim = 0x28DA80, kItemColourA = 0x28DAA4, kItemColourB = 0x28DAB0, kItem = 0x28DACC;
constexpr Site kCursorColour = 0x28DB08, kCursor = 0x28DB28, kCursorSave = 0x28DB34, kCursorGauge = 0x28DB44, kCursorFade = 0x28DB64, kCursorWidth = 0x28DB7C, kCursorGrow = 0x28DB8C;
constexpr Site kBarColour = 0x28DBBC, kBar = 0x28DBD4, kBarEndColour = 0x28DBF0, kBarEnd = 0x28DC10, kShadeColour = 0x28DC38, kShade = 0x28DC50, kShadeEndColour = 0x28DC6C, kShadeEnd = 0x28DC8C;
constexpr Site kCarCamera = 0x28DFE4;   // (the view call `0x220E10`'s site is the scene's: the request stands for it)
constexpr Site kPlatform = 0x28DCF8, kPlatformColour = 0x266A50;   // the platform call, and the colour fetched inside it
constexpr Site kCursorRestore = 0x28DC98, kStateA = 0x28DCBC, kCarGauge = 0x28DE10, kCarPaint = 0x28DF5C, kCarScene = 0x28DFD8;
constexpr Site kBand = 0x28E028, kLinesSave = 0x28E034, kLinesGauge = 0x28E04C, kLinesFade = 0x28E064, kLineColourA = 0x28E070, kLineColourB = 0x28E07C, kLine = 0x28E0A0;
constexpr Site kLineDimColourA = 0x28E0A8, kLineDimColourB = 0x28E0B4, kLineDim = 0x28E0D4, kLinesRestore = 0x28E0EC, kStateB = 0x28E110;
// ---- 0x28C110 ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kSwShift = 0x28C180, kSwSaveA = 0x28C198, kSwSaveB = 0x28C1A8, kSwGaugeA = 0x28C1C0, kSwFadeA = 0x28C1D8, kSwGaugeB = 0x28C1E8, kSwFadeB = 0x28C200;
constexpr Site kSwLabelColourA = 0x28C268, kSwLabelColourB = 0x28C274, kSwLabel = 0x28C294, kSwFrameColour = 0x28C2A4, kSwFrame = 0x28C2C4, kSwFillGauge = 0x28C2D8, kSwFill = 0x28C370;
constexpr Site kSwRestoreA = 0x28C380, kSwRestoreB = 0x28C38C, kSwMarkShift = 0x28C3BC, kSwMarkColour = 0x28C3DC, kSwMark = 0x28C3FC, kSwSave2A = 0x28C408, kSwSave2B = 0x28C414;
constexpr Site kSwGauge2A = 0x28C424, kSwFade2A = 0x28C43C, kSwGauge2B = 0x28C44C, kSwFade2B = 0x28C464, kSwTagColourA = 0x28C474, kSwTagColourB = 0x28C480, kSwTag = 0x28C49C, kSwRestore2A = 0x28C4A8;
// ---- 0x28C4E0 ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kRgbSaveA = 0x28C584, kRgbSaveB = 0x28C598, kRgbGaugeA = 0x28C5A8, kRgbFadeA = 0x28C5C0, kRgbGaugeB = 0x28C5D8, kRgbFadeB = 0x28C5F0;
constexpr Site kRgbBoxColour[6][2] = {{0x28C604, 0x28C610}, {0x28C648, 0x28C654}, {0x28C680, 0x28C68C}, {0x28C6B8, 0x28C6C4}, {0x28C6F0, 0x28C6FC}, {0x28C728, 0x28C734}};
constexpr Site kRgbBoxLine[6] = {0x28C63C, 0x28C678, 0x28C6B0, 0x28C6E8, 0x28C720, 0x28C758};
constexpr Site kRgbNameColour = 0x28C780, kRgbName = 0x28C798, kRgbArrowColourA = 0x28C7A0, kRgbArrowA = 0x28C7B8, kRgbArrowColourB = 0x28C7C0, kRgbArrowB = 0x28C7D8;
constexpr Site kRgbLightGauge = 0x28C810, kRgbChannelGauge = 0x28C90C, kRgbFill = 0x28C9CC, kRgbWellColour = 0x28C9FC, kRgbWell = 0x28CA14, kRgbWidth = 0x28CA24, kRgbValueColour = 0x28CA48, kRgbValue = 0x28CA64;
constexpr Site kRgbRestoreA = 0x28CA7C, kRgbRestoreB = 0x28CA88, kRgbMark = 0x28CAE0, kRgbPreviewGauge = 0x28CAF8, kRgbPreview = 0x28CB60;
// ---- 0x28CB98 ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kPalSaveA = 0x28CBF4, kPalSaveB = 0x28CC08, kPalGaugeA = 0x28CC24, kPalFadeA = 0x28CC3C, kPalGaugeB = 0x28CC4C, kPalFadeB = 0x28CC64;
constexpr Site kPalBoxColour[6][2] = {{0x28CC74, 0x28CC80}, {0x28CCB4, 0x28CCC0}, {0x28CCEC, 0x28CCF8}, {0x28CD24, 0x28CD30}, {0x28CD5C, 0x28CD68}, {0x28CD94, 0x28CDA0}};
constexpr Site kPalBoxLine[6] = {0x28CCAC, 0x28CCE4, 0x28CD1C, 0x28CD54, 0x28CD8C, 0x28CDC4};
constexpr Site kPalGauge = 0x28CE0C, kPalFill = 0x28CE78, kPalWellColour = 0x28CEA0, kPalWell = 0x28CEB8, kPalRestoreA = 0x28CEE0;
// ---- 0x28BFB8 ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kSetFrameColour = 0x28C030, kSetFrame = 0x28C050, kSetWell = 0x28C09C, kSetFill = 0x28C0C4;

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kStringFormat = 0x3342B0;
constexpr std::uint32_t kRectBlock = 0x1D6AD00;   // the rectangle the page's fills write before each call
// The item lists by sub-page: the executable's tables of fifteen-byte texts (page 5 lists the owned cars' names, `0x304B90 + 0x18 model`).
struct ItemList {
  std::uint32_t table;
  int count, step, top;
};
constexpr std::uint32_t kEntryBytes = 15;
constexpr std::uint32_t kTitles[7] = {0, 0x32EF28, 0x32EF38, 0x32EF48, 0x32EF60, 0x32EF78, 0x32EF88};
constexpr std::uint32_t kSwatchFirst = 0x32ED38, kSwatchNumbered = 0x32ED48, kSwatchTag = 0x3342B8, kChannelNames = 0x32ED58, kPercentFormat = 0x3342C0;
constexpr std::uint32_t kPalette = 0x30C0E0;
constexpr std::uint32_t kCameraPitch = 0x30C1A0, kCameraY = 0x30C1A8;
constexpr std::uint32_t kSpinA = 0x333824, kSpinALimit = 0x333828, kSpinAStep = 0x33382C, kSpinB = 0x333830, kSpinBLimit = 0x333834, kSpinBStep = 0x333838, kCameraX = 0x33383C;

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
int toInt(float v) { return static_cast<int>(v); }   // the game's `0x2D2C40`: truncation

ItemList itemsOf(MenuKit& kit, std::uint32_t page, const OwnedCars& cars) {
  switch (page) {
    case kList: return {0x32EDB0, 9, 0x18, 0x42};
    case kStyle: return {0x32EE38, kit.record().emblem_unlock_level + 1, 0x1E, 100};
    case kColours: return {0x32EF08, 2, 0x1A, 0x5F};
    case kSet: return {0x32EEA8, 3, 0x2E, 0x72};
    case kPreset: return {0x32EE68, 4, 0x1E, 100};
    case kCar: return {kit::ext::car_table::kNames, cars.count, 0x15, 0x50};
    case kVariant: return {0x32EED8, 3, 0x1E, 100};
    default: return {0, 0, 0, 0};
  }
}

std::uint32_t itemText(std::uint32_t page, const ItemList& list, const OwnedCars& cars, int i) {
  if (page == kCar) return kit::ext::car_table::nameText(cars.models[static_cast<std::size_t>(i) % cars.models.size()]);
  return exeText(list.table + kEntryBytes * static_cast<std::uint32_t>(i));
}

// A swatch as the sprites take it: each channel halved, the alpha above.
std::uint32_t halved(const career::Record& r, int set, int swatch, std::uint32_t alpha) {
  const career::Rgb& c = r.team_colours[static_cast<std::size_t>(set) % r.team_colours.size()][static_cast<std::size_t>(swatch) & 3];
  return asWord(c.r >> 1) + (alpha << 24) + asWord(c.b >> 1) * 0x10000 + asWord(c.g >> 1) * 0x100;
}

// The box of six lines the RGB editor and the palette draw round their cursor: each line's two colours fetched first.
void cursorBox(MenuKit& kit, const Site (&colours)[6][2], const Site (&lines)[6], int x0, int x1, int y0, int y1, int innerRight, int innerLeft) {
  const int ends[6][4] = {{x0, y0, x1, y0}, {x1, y0, x1, y1}, {x1, y1, x0, y1}, {x0, y1, x0, y0}, {innerRight, y0, innerRight, y1}, {innerLeft, y1, innerLeft, y0}};
  for (int i = 0; i < 6; ++i) {
    const std::uint32_t a = kit.colour(colours[i][0], 0xF3);
    const std::uint32_t b = kit.colour(colours[i][1], 0xF3);
    gradientLine(kit, lines[i], ends[i][0], ends[i][1], ends[i][2], ends[i][3], a, b, 0xFFFFFF);
  }
}

// The fade both editors start with: the entries 0xF6 and 0xF3 saved and faded in by the page's widening timer.
void editorFade(MenuKit& kit, Site saveA, Site saveB, Site gaugeA, Site fadeA, Site gaugeB, Site fadeB) {
  const int wide = asInt(kit.word(word::kTimer24));
  kit.colourSave(saveA, 0, 0xF6);
  kit.colourSave(saveB, 1, 0xF3);
  kit.colourFade(fadeA, 0xF6, toInt(127.0f - kit.gauge(gaugeA, wide, 0x12, 0x7F)) & 0xFF);
  kit.colourFade(fadeB, 0xF3, toInt(127.0f - kit.gauge(gaugeB, wide, 0x12, 0x7F)) & 0xFF);
}

// The car the page shows: its spin (`0x1E3084C`, from the frame counter, faster while the page is widened), the camera's x by the widening, and the scene's calls (the paint, the light set, the object's
// pose and draw: library calls, uncompared). The request carries what a host needs to draw it.
void carScene(MenuKit& kit) {
  const int wide = asInt(kit.word(word::kTimer24));
  const float ticks = static_cast<float>(asInt(kit.word(word::kTimer20)));
  float spin;
  if (wide == 0x12) {
    spin = ticks * kit.exeReal(kSpinA) * 0.5f;
    while (kit.exeReal(kSpinALimit) < spin) spin -= kit.exeReal(kSpinAStep);
  } else {
    spin = ticks * kit.exeReal(kSpinB) * 0.5f;
    while (kit.exeReal(kSpinBLimit) < spin) spin -= kit.exeReal(kSpinBStep);
  }
  // The platform under the car (`0x2669F0(11.0)` with the pose record at x 0, z -2000: its colour 0x75 fetched inside it, the garage's request).
  kit.colour(kPlatformColour, 0x75);
  kit::ext::runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::GaragePlatform), kPlatform, {std::bit_cast<std::uint32_t>(0.0f), std::bit_cast<std::uint32_t>(-2000.0f), std::bit_cast<std::uint32_t>(11.0f), 0});   // (the host's set holds the page's car in its slot 0)
  kit.word(blockIndex(0x1E3084C)) = std::bit_cast<std::uint32_t>(spin);
  const float eased = kit.gauge(kCarGauge, wide, 0x12, 0xC);
  paintCar(kit, kCarPaint);
  // The camera (`0x28D288`'s stores into the block 0x1DE0E10): the pitch the executable's word `0x30C1A0`, no yaw; the eye the point (0, 0, -100) turned by the pitch, moved by (x, -10 + `0x30C1A8`, -2000) where
  // x is `0x33383C` less the page's eased width (the game keeps it in `0x30C1A4`). The view call `0x220E10` and the car's draw `0x201540` are the scene's.
  const float pitch = kit.exeReal(kCameraPitch) + 0.0f;
  const core::Vec4 turned = core::transform(core::rotateRows(core::rotationX(pitch), core::identity()), core::Vec4{0.0f, 0.0f, -100.0f, 1.0f});
  const float eyeX = turned.x + (kit.exeReal(kCameraX) - eased);
  const float eyeY = (turned.y - 10.0f) + kit.exeReal(kCameraY);
  const float eyeZ = turned.z - 2000.0f;
  kit::ext::runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::CarCamera), kCarCamera,
                               {std::bit_cast<std::uint32_t>(0.0f), std::bit_cast<std::uint32_t>(pitch), std::bit_cast<std::uint32_t>(eyeX), std::bit_cast<std::uint32_t>(eyeY), std::bit_cast<std::uint32_t>(eyeZ), 0});
  const std::optional<std::uint32_t> row = cursorRow(kit, static_cast<int>(kit.word(factory::kCarCursor)));
  if (row) kit::ext::runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::FactoryCar), kCarScene, {*row, std::bit_cast<std::uint32_t>(spin)});
}

}  // namespace

void drawPreview(MenuKit& kit, std::uint32_t page) {
  const OwnedCars cars = ownedCars(kit);
  const ItemList list = itemsOf(kit, page, cars);
  kit.word(word::kCounter) += 1;
  kit.word(word::kTimer20) += 1;
  if (page >= kStyle && page <= kVariant) {
    const bool variant = page == kVariant;
    const std::uint32_t title = exeText(kTitles[page]);
    const int width = kit.textWidth(variant ? kTitleWidthVariant : kTitleWidth, 0, title);
    const std::uint32_t front = kit.colour(variant ? kTitleColourVariantA : kTitleColourA, 0xFB);
    const std::uint32_t back = kit.colour(variant ? kTitleColourVariantB : kTitleColourB, 0xF6);
    kit.textShadow(variant ? kTitleVariant : kTitle, 0, 0x140 - width / 2, 0x3C, title, front, back);
  }
  const career::Record& r = kit.record();
  const std::uint32_t sel = kit.word(word::kSelV);
  for (int i = 0, y = list.top; i < list.count; ++i, y += list.step) {
    const std::uint32_t text = bufferText(kit.context().frame, kStringFormat, {FormatArg::text(itemText(page, list, cars, i))});
    if (page == kSet && r.emblem_unlock_level == 1 && i > 0) {
      const std::uint32_t front = kit.colour(kItemDimA, 0xF7);
      const std::uint32_t back = kit.colour(kItemDimB, 0xF6);
      kit.textShadow(kItemDim, 6, 0x2E, y, text, front, back);
    } else {
      const std::uint32_t front = kit.colour(kItemColourA, asWord(i) == sel ? 0xF8 : 0xFB);
      const std::uint32_t back = kit.colour(kItemColourB, 0xF6);
      kit.textShadow(kItem, 6, 0x2E, y, text, front, back);
    }
  }
  // The cursor: a corner, then the bar grown to the item's width and its end, twice (the second over the entry dimmed by 0x50).
  const int y = list.top + asInt(sel) * list.step;
  const int counter = asInt(kit.word(word::kCounter));
  kit.sprite(kCursor, 0x5F, 0xE, y - 2, 0xFFFFFF, 1, kit.colour(kCursorColour, 0xFB));
  kit.colourSave(kCursorSave, 0, 0xFB);
  kit.colourFade(kCursorFade, 0xFB, toInt(127.0f - kit.gauge(kCursorGauge, counter, 0x12, 0x7F)) & 0xFF);
  // The width is measured on the item's stack slot (fifteen bytes a slot), not on the formatted copy.
  const std::uint32_t slotText = itemText(page, list, cars, asInt(sel)) & 0x3FFFFFu;
  const int width = kit.textWidth(kCursorWidth, 6, stackSlotText(slotText, sel * kEntryBytes));
  const int grown = toInt(kit.gauge(kCursorGrow, counter, 0x12, width));
  kit.spriteWidth(kBar, 0x52, 0x23, y - 4, grown + 0xC, kit.colour(kBarColour, 0xFB));
  kit.sprite(kBarEnd, 0x56, grown + 0x2F, y - 4, 0xFFFFFF, 1, kit.colour(kBarEndColour, 0xFB));
  kit::ext::runner::colourDarken(kit, 0xFB, 0x50);
  kit.spriteWidth(kShade, 0x53, 0x23, y - 4, grown + 0xC, kit.colour(kShadeColour, 0xFB));
  kit.sprite(kShadeEnd, 0x57, grown + 0x2F, y - 4, 0xFFFFFF, 1, kit.colour(kShadeEndColour, 0xFB));
  kit.colourRestore(kCursorRestore, 0, 0xFB);
  kit.drawState(kStateA, {0, 0, 0, 0, 0, 0, 0, 0});
  if (kit.word(factory::kCarStage) == 0) carScene(kit);
  // The dark band over the top, then the scan lines faded in by the widening timer.
  kit.fill(kBand, kRectBlock, 0, 0, 0x280, 0x30, 0x80000000u, 0xFFFFFF, 1);
  const int wide = asInt(kit.word(word::kTimer24));
  kit.colourSave(kLinesSave, 0, 0x8F);
  kit.colourFade(kLinesFade, 0x8F, toInt(kit.gauge(kLinesGauge, wide, 0x12, 0x1C)) & 0xFF);
  for (int line = 0; line < 0x1C0; line += 4) {
    const std::uint32_t a = kit.colour(kLineColourA, 0x8F);
    const std::uint32_t b = kit.colour(kLineColourB, 0x8F);
    kit.linePacket(kLine, 0, line, 0x280, line, a, b, 1);
    const std::uint32_t c = kit.colour(kLineDimColourA, 0x8E);
    const std::uint32_t d = kit.colour(kLineDimColourB, 0x8E);
    kit.linePacket(kLineDim, 0, line + 2, 0x280, line + 2, c, d, 1);
  }
  kit.colourRestore(kLinesRestore, 0, 0x8F);
  kit.drawState(kStateB, {1, 6, 0x40, 1, 0, 0, 1, 2});
}

void drawSwatchList(MenuKit& kit, Site tail, int swatch, int level) {
  career::Record& r = kit.record();
  const int set = currentSet(r);
  for (int i = 0; i < 4; ++i) {
    const bool selected = i == swatch;
    int shift = 0;
    if (selected) {
      shift = toInt(kit.gauge(kSwShift, level, 0x12, swatch * -0x18));
    } else {
      kit.colourSave(kSwSaveA, 0, 0xFB);
      kit.colourSave(kSwSaveB, 1, 0xF6);
      kit.colourFade(kSwFadeA, 0xFB, toInt(kit.gauge(kSwGaugeA, level, 0x12, 0x7F)) & 0xFF);
      kit.colourFade(kSwFadeB, 0xF6, toInt(kit.gauge(kSwGaugeB, level, 0x12, 0x7F)) & 0xFF);
    }
    const std::uint32_t label = i == 0 ? bufferText(kit.context().frame, kSwatchFirst, {}) : bufferText(kit.context().frame, kSwatchNumbered, {FormatArg::number(i + 1)});
    const std::uint32_t front = kit.colour(kSwLabelColourA, selected ? 0xF8 : 0xFB);
    const std::uint32_t back = kit.colour(kSwLabelColourB, 0xF6);
    kit.textShadow(kSwLabel, 6, 0x32, i * 0x18 + shift + 0x92, label, front, back);
    const int y = i * 0x18 + shift + 0x90;
    kit.sprite(kSwFrame, 0x5A, 0x8A, y, 0xFFFFFF, 1, kit.colour(kSwFrameColour, 0xFB));
    const int alpha = toInt(128.0f - kit.gauge(kSwFillGauge, selected ? 0 : level, 0x12, 0x80));
    kit.sprite(kSwFill, 0x5F, 0x8A, y, 0xFFFFFF, 1, halved(r, set, i, asWord(alpha)));
    if (!selected) {
      kit.colourRestore(kSwRestoreA, 0, 0xFB);
      kit.colourRestore(kSwRestoreB, 1, 0xF6);
    }
  }
  const int shift = toInt(kit.gauge(kSwMarkShift, level, 0x12, swatch * -0x18));
  kit.sprite(kSwMark, 0x5C, 0x24, swatch * 0x18 + shift + 0x94, 0xFFFFFF, 1, kit.colour(kSwMarkColour, 0xFB));
  kit.colourSave(kSwSave2A, 0, 0xFB);
  kit.colourSave(kSwSave2B, 1, 0xF6);
  kit.colourFade(kSwFade2A, 0xFB, toInt(kit.gauge(kSwGauge2A, level, 0x12, 0x7F)) & 0xFF);
  kit.colourFade(kSwFade2B, 0xF6, toInt(kit.gauge(kSwGauge2B, level, 0x12, 0x7F)) & 0xFF);
  const std::uint32_t front = kit.colour(kSwTagColourA, 0xFB);
  const std::uint32_t back = kit.colour(kSwTagColourB, 0xF6);
  kit.textShadow(kSwTag, 5, 0x9E, swatch * 0x18 + shift + 0x93, exeText(kSwatchTag), front, back);
  kit.colourRestore(kSwRestore2A, 0, 0xFB);
  kit.colourRestore(tail, 1, 0xF6);   // a tail call: the caller's site
}

void drawRgbEditor(MenuKit& kit, int swatch, int part) {
  career::Record& r = kit.record();
  const int set = currentSet(r);
  const int wide = asInt(kit.word(word::kTimer24));
  editorFade(kit, kRgbSaveA, kRgbSaveB, kRgbGaugeA, kRgbFadeA, kRgbGaugeB, kRgbFadeB);
  const int y0 = part * 0x1E + 0x8A, y1 = part * 0x1E + 0xA4;
  cursorBox(kit, kRgbBoxColour, kRgbBoxLine, 0xA8, 0xC4, y0, y1, 0xC5, 0xA9);
  const std::uint32_t name = bufferText(kit.context().frame, kStringFormat, {FormatArg::text(exeText(kChannelNames + 8 * static_cast<std::uint32_t>(part)))});
  kit.text(kRgbName, 5, 0xCE, part * 0x1E + 0x8E, name, kit.colour(kRgbNameColour, part + 0xA7));
  arrow(kit, kRgbArrowA, 0xD8, part * 0x1E + 0xA1, 6, 2, kit.colour(kRgbArrowColourA, 0xF3));
  arrow(kit, kRgbArrowB, 0x113, part * 0x1E + 0xA1, 6, 3, kit.colour(kRgbArrowColourB, 0xF3));
  for (int i = 0; i < 4; ++i) {
    std::uint32_t fill;
    std::uint32_t value;
    if (i == 3) {
      const int alpha = toInt(kit.gauge(kRgbLightGauge, wide, 0x12, 0x80));
      const int red = channel(r, set, swatch, 0), green = channel(r, set, swatch, 1), blue = channel(r, set, swatch, 2);
      fill = asWord(alpha) * 0x1000000u + asWord((red + green + blue) / 3) * 0x10101u;
      value = bufferText(kit.context().frame, kPercentFormat, {FormatArg::number(((red - 0x14) * 100 / 0xB4 + (green - 0x14) * 100 / 0xB4 + (blue - 0x14) * 100 / 0xB4) / 3)});
    } else {
      const int alpha = toInt(kit.gauge(kRgbChannelGauge, wide, 0x12, 0x80));
      const int c = channel(r, set, swatch, i);
      fill = asWord(alpha) * 0x1000000u + (asWord(c) << (i * 8));
      value = bufferText(kit.context().frame, kPercentFormat, {FormatArg::number((c - 0x14) * 100 / 0xB4)});
    }
    const int y = i * 0x1E;
    kit.fill(kRgbFill, kRectBlock, 0xAB, y + 0x8E, 0x17, 0x15, fill, 0xFFFFFF, 1);
    kit.fill(kRgbWell, kRectBlock, 0xAF, y + 0x93, 0x17, 0x15, kit.colour(kRgbWellColour, 0xF6), 0xFFFFFF, 1);
    const int width = kit.textWidth(kRgbWidth, 6, value);
    kit.text(kRgbValue, 6, 0x10E - width, y + 0x9D, value, kit.colour(kRgbValueColour, i == part ? 0xF8 : 0xFB));
  }
  kit.colourRestore(kRgbRestoreA, 0, 0xF6);
  kit.colourRestore(kRgbRestoreB, 1, 0xF3);
  // The mark (`0x24C0D0(model 0x1E30880, 3, 0xB310)` with the pose record at x 98, y 210, scale 0.5: a flat model of the round models, its request as the class page's) and the swatch's preview disc
  // `0x259B18(0x62, 0xD2, 0x2E, colour)`: drawing the trace does not log; the requests are the builder's (D1990).
  kit::ext::race::helper(kit, kRgbMark, 0x24C0D0, {kit.word(blockIndex(0x1E30880)), 3, 0xB310});
  kit::ext::runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::ClassMesh), kRgbMark,
                               {3, 0xB310, std::bit_cast<std::uint32_t>(98.0f), std::bit_cast<std::uint32_t>(210.0f), std::bit_cast<std::uint32_t>(0.5f), kit.state().kit.colours[0xF3]});
  const int alpha = toInt(kit.gauge(kRgbPreviewGauge, wide, 0x12, 0x80));
  const std::uint32_t preview = asWord(alpha) * 0x1000000u + asWord(channel(r, set, swatch, 2)) * 0x10000u + asWord(channel(r, set, swatch, 1)) * 0x100u + asWord(channel(r, set, swatch, 0));
  kit::ext::race::helper(kit, kRgbPreview, 0x259B18, {0x62, 0xD2, 0x2E, preview});
  kit::ext::runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::FlatDisc), kRgbPreview, {0x62, 0xD2, 0x2E, preview});
}

void drawPalette(MenuKit& kit, Site tail, int column, int row) {
  const int wide = asInt(kit.word(word::kTimer24));
  const int x = column * 0x20;
  editorFade(kit, kPalSaveA, kPalSaveB, kPalGaugeA, kPalFadeA, kPalGaugeB, kPalFadeB);
  cursorBox(kit, kPalBoxColour, kPalBoxLine, x + 0x9E, x + 0xBA, row * 0x1E + 0x8A, row * 0x1E + 0xA4, x + 0xBB, x + 0x9F);
  for (int c = 0; c < 4; ++c)
    for (int w = 0; w < 4; ++w) {
      const int alpha = toInt(kit.gauge(kPalGauge, wide, 0x12, 0x80));
      const std::uint32_t entry = kPalette + static_cast<std::uint32_t>(c * 4 + w) * 0xC;
      const std::uint32_t colour = asWord(alpha) * 0x1000000u + kit.exeWord(entry + 8) * 0x10000u + kit.exeWord(entry + 4) * 0x100u + kit.exeWord(entry);
      kit.fill(kPalFill, kRectBlock, c * 0x20 + 0xA1, w * 0x1E + 0x8E, 0x17, 0x15, colour, 0xFFFFFF, 1);
      kit.fill(kPalWell, kRectBlock, c * 0x20 + 0xA5, w * 0x1E + 0x93, 0x17, 0x15, kit.colour(kPalWellColour, 0xF6), 0xFFFFFF, 1);
    }
  kit.colourRestore(kPalRestoreA, 0, 0xF6);
  kit.colourRestore(tail, 1, 0xF3);   // a tail call: the caller's site
}

void drawSetsPreview(MenuKit& kit) {
  const career::Record& r = kit.record();
  for (int set = 0; set < 3; ++set)
    for (int sw = 0, x = 0x5E; sw < 4; ++sw, x += 0x1B) {
      kit.sprite(kSetFrame, 0x5B, x, set * 0x2E + 0x86, 0xFFFFFF, 1, kit.colour(kSetFrameColour, 0xFB));
      const std::uint32_t colour = halved(r, set, sw, 0x80);
      kit.spriteWidth(kSetWell, 0x55, x + 1, set * 0x2E + 0x89, 0xE, colour);
      kit.sprite(kSetFill, 0x59, x + 0xF, set * 0x2E + 0x89, 0xFFFFFF, 1, colour);
    }
}

}  // namespace kamata::ui::menu::factory::car
