// The controller page's drawings (docs/behaviour/menus/controller1_setup.md "The drawings"): the type pages' arrows `0x2BB0A0`, the leader lines `0x2BAA18`, the page `0x2BAEF8` with its titles `0x2BAE68` and
// the pad's picture `0x292A48`. Sites are the return addresses of the original's calls (the trace's `ra`).
#include "ui/menu/kit/ext/controller_page_parts.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::controller_page::detail {

namespace {

std::uint32_t asWord(std::int32_t v) { return static_cast<std::uint32_t>(v); }
std::int32_t asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// ---- 0x2BB0A0 ----
constexpr Site kLeftStatus = 0x2BB1A8, kLeftLit = 0x2BB1E0, kLeftDim = 0x2BB1FC, kRightStatus = 0x2BB204, kRightLit = 0x2BB23C, kRightDim = 0x2BB258;

// ---- 0x2BAA18 ----
constexpr Site kLinesStatus = 0x2BAB7C, kLinesPosition = 0x2BABA8, kLabel = 0x2BAC74, kMark = 0x2BACA4, kLinePart = 0x2BAD14, kLineWhole = 0x2BAD58;
constexpr std::uint32_t kLineTables = 0x314970, kLabels = 0x316950;
constexpr std::uint16_t kLinesEnd = 0xFFFF;
constexpr std::uint32_t kEntryBytes = 0x18;   // a record of 12 halfwords: point count, label offset, four points, label, length
constexpr std::uint32_t kLineColour = 0x80FFFFFF;

// ---- 0x2BAEF8, 0x2BAE68 (its second text is a tail call: the page's return address of it) ----
constexpr Site kTypeTitleColour = 0x2BAE98, kTypeTitle = 0x2BAEB0, kPadNameColour = 0x2BAED4, kPadName = 0x2BAF70;
constexpr Site kScanColour0 = 0x2BAF90, kScanColour1 = 0x2BAF9C, kScan = 0x2BAFC0;
constexpr std::uint32_t kTypeNames = 0x316970, kPadNames = 0x316990, kPadNameStride = 12;
constexpr int kPadTypes = 5;

// ---- the glow: the oval `0x25A110(0x140, 0xB4, 0x140, 0xE0)` (half-axes 320 and 180, centre (320, 224); its call's return address `0x2BAF84`) and the page's inline sprite packet (`0x2BAFEC` to `0x2BB09C`, kicked by
// the tail call `0x21FCE8`: the colour (100, 132, 121) from (0, 44) to (640, 404), z 0xFFFFF; `view::page_fill_packet`) ----
constexpr Site kGlow = 0x2BAF84, kTealCallSite = 0x2BA5C8;   // the kick is a tail call (`j 0x21FCE8` at 0x2BB094): its site is the return address of the step's call of the page: the jal at 0x2BA5C0, return address 0x2BA5C8
constexpr std::uint32_t kTealX = 0, kTealY = 44, kTealWidth = 640, kTealHeight = 360, kTealColour = 0x80798464, kTealDepth = 0xFFFFF;

// ---- 0x292A48 ----
// Picture 4 is proved by W4; the other pictures' sites are read from the disassembly (the sprite every picture but 4 ends with is one call, at 0x292CFC).
struct Sprite {
  Site site;
  int id, x, y;
};
constexpr Sprite kPictures[kPadTypes][5] = {
    {{0x292AAC, 0x89, 0x18A, 0xB2}, {0x292ACC, 0x8A, 0x1A4, 0xCC}, {0x292AEC, 0x8B, 0x18A, 0xE6}, {0x292D04, 0x8C, 0x170, 0xCC}, {}},
    {{0x292B20, 0x92, 0x18A, 0xA5}, {0x292B40, 0x93, 0x1A0, 0xBB}, {0x292B60, 0x94, 0x18A, 0xD1}, {0x292D04, 0x95, 0x174, 0xBB}, {}},
    {{0x292B94, 0x8E, 0x188, 0x8C}, {0x292BB4, 0x8F, 0x19E, 0xA2}, {0x292BD4, 0x90, 0x188, 0xB8}, {0x292BF4, 0x91, 0x172, 0xA2}, {0x292D04, 0x8D, 0x11F, 0x70}},
    {{0x292CA4, 0x89, 0x18B, 0xB0}, {0x292CC4, 0x8A, 0x1A5, 0xCA}, {0x292CE4, 0x8B, 0x18B, 0xE4}, {0x292D04, 0x8C, 0x171, 0xCA}, {}},
    {{0x292DA8, 0x89, 0x18A, 0xAF}, {0x292DC8, 0x8A, 0x1A3, 0xC9}, {0x292DE8, 0x8B, 0x18A, 0xE3}, {0x292E08, 0x8C, 0x16F, 0xC9}, {}}};
struct Fill {
  Site site;
  int x, y, w, h;
  std::uint32_t colour;
};
constexpr Fill kPictureFills[2][2] = {{{0x292C4C, 0x13A, 0xFA, 9, 2, 0x800000F0}, {0x292C84, 0x139, 0xF9, 0xB, 4, 0x80000000}},    // picture 3
                                      {{0x292D50, 0x139, 0xF9, 9, 2, 0x800000F0}, {0x292D88, 0x138, 0xF8, 0xB, 4, 0x80000000}}};   // picture 4
constexpr Site kPicturePacket = 0x292E10, kPictureFrame = 0x292E30;
constexpr std::uint32_t kFillRect = 0x1D6AD10;
constexpr int kPictureOfType[kPadTypes] = {0, 3, 4, 1, 2};

// The table of leader lines `0x2BAA18` reads for the page's pad type and flags.
std::uint32_t leaderTable(const Page& p) {
  const bool analog = (p.rec(kFlags) & kFlagAnalog) != 0;
  const bool chosenSecond = p.rec(kChosen) == 2;
  switch (p.rec(kPadType)) {
    case 0: return 0x314A14;
    case 1: return analog ? 0x314974 : (chosenSecond ? 0x3149A0 : 0x314980);
    case 2: return analog ? 0x3149A8 : (chosenSecond ? 0x3149D4 : 0x3149B4);
    case 3: return 0x3149DC;
    case 4: return 0x3149F4;
    default: return 0;
  }
}

std::int32_t half(MenuKit& kit, std::uint32_t at) { return static_cast<std::int32_t>(static_cast<std::int16_t>(kit.exeHalf(at))); }

// One record of leader lines at `entry`: its label and mark at the last point, and the lines up to the length animation 7 has reached.
void leaderEntry(MenuKit& kit, const Page& p, std::uint32_t entry) {
  const std::int32_t points = half(kit, entry);
  std::int32_t length = half(kit, entry + 0x16);
  std::uint32_t colour = 0x80808080;
  if (status(kit, p, kLinesStatus, kLinesEntry) == 1) {
    const std::int32_t at = race::animationPosition(kit, kLinesPosition, kLinesEntry, p.animation(kLinesEntry));
    if (at < 0x14) {
      colour = 0x808080;
      length = (length * at) / 0x14;
    } else {
      colour = asWord((((at - 0x14) * 0x80) / 10) << 24) | 0xFFFFFF;
    }
  }
  const std::uint32_t last = entry + static_cast<std::uint32_t>(points) * 4;   // the last point (the points start at halfword 2)
  const std::int32_t lastX = half(kit, last), lastY = half(kit, last + 2);
  const std::uint32_t label = kit.exeWord(kLabels + static_cast<std::uint32_t>(half(kit, entry + 0x14)) * 4);
  kit.text(kLabel, 7, lastX + half(kit, entry + 2) - 7, lastY - 6, exeText(label), colour);
  kit.sprite(kMark, 0x5F, lastX - 7, lastY - 7, 0xFFFFFF, 1, colour);
  for (std::int32_t i = 0; i < points - 1; ++i) {
    const std::uint32_t at = entry + 4 + static_cast<std::uint32_t>(i) * 4;
    const std::int32_t x0 = half(kit, at), y0 = half(kit, at + 2), x1 = half(kit, at + 4), y1 = half(kit, at + 6);
    const std::int32_t dx = x1 - x0, dy = y1 - y0;
    if (dx == 0 && dy == 0) continue;
    const std::int32_t along = dx != 0 ? dx : dy;
    const std::int32_t span = along < 0 ? -along : along;
    if (length < span) {   // the line ends inside this segment
      const std::int32_t reach = along < 0 ? -length : length;
      gradientLine(kit, kLinePart, x0, y0, dx != 0 ? x0 + reach : x1, dx != 0 ? y1 : y0 + reach, kLineColour, kLineColour, 0xFFFFFF);
      return;
    }
    gradientLine(kit, kLineWhole, x0, y0, x1, y1, kLineColour, kLineColour, 0xFFFFFF);
    length -= span;
  }
}

void padPicture(MenuKit& kit, int picture, std::uint32_t colour) {
  if (picture >= 3)
    for (const Fill& f : kPictureFills[picture - 3]) kit.fill(f.site, kFillRect, f.x, f.y, f.w, f.h, f.colour, 0xFFFFFF, 1);
  for (const Sprite& s : kPictures[picture])
    if (s.site != 0) kit.sprite(s.site, s.id, s.x, s.y, 0xFFFFFF, 1, colour);
  kit.directPacket(kPicturePacket, 0x258350, {0x17, 0, 0, 0});
  kit.sprite(kPictureFrame, 0x38, 0xA6, 0x5A, 0xFFFFFF, 1, colour);
  // The pad's model is a GS packet of its own (`0x21F980` with the model of `0x1E30670[picture + 0x18]`): not drawn by Kamata.
}

}  // namespace

std::int32_t status(MenuKit& kit, const Page& p, Site site, int entry) { return race::animationStatus(kit, site, entry, p.animation(entry)); }

void arrows(MenuKit& kit, const Page& p, int variant) {
  struct Place {
    Site litColour, dimColour;
    int leftX, rightX, y, dimId;
  };
  constexpr Place kPlaces[4] = {{0x2BB114, 0x2BB124, 0x2C, 0x250, 0xD6, 0xF5}, {0x2BB13C, 0x2BB14C, 0xF4, 0x188, 0x136, 0xF6}, {0x2BB164, 0x2BB174, 0xE0, 0x19C, 0x122, 0xF6}, {0x2BB188, 0x2BB198, 0xE0, 0x19A, 0x157, 0xF6}};
  const Place& at = kPlaces[variant];
  const std::uint32_t lit = kit.colour(at.litColour, 0xF0);
  const std::uint32_t dim = kit.colour(at.dimColour, at.dimId);
  constexpr int kSize = 0x18;
  if (status(kit, p, kLeftStatus, kLeftArrowEntry) == 1) arrow(kit, kLeftLit, at.leftX, at.y, kSize, 2, lit);
  else arrow(kit, kLeftDim, at.leftX, at.y, kSize, 2, dim);
  if (status(kit, p, kRightStatus, kRightArrowEntry) == 1) arrow(kit, kRightLit, at.rightX, at.y, kSize, 3, lit);
  else arrow(kit, kRightDim, at.rightX, at.y, kSize, 3, dim);
}

void padGlyph(MenuKit& kit, Site packetSite, int x, int y, std::uint32_t colour, int kind) {
  constexpr int kSprites[4] = {0xCC, 0xC9, 0xCA, 0xCB};   // by kind 0 to 3
  constexpr Site kSprite = 0x2BAE34, kSpriteOfThree = 0x2BAE58;
  if (kind >= 0 && kind < 4) kit.sprite(kind == 3 ? kSpriteOfThree : kSprite, kSprites[kind], x, y, 0xFFFFFF, 1, colour);
  kit.directPacket(packetSite, 0x258350, {0x17, 0, 0, 0});
}

void pressureBar(MenuKit& kit, int value) {
  constexpr Site kBar = 0x2BB83C, kKnob = 0x2BB868, kColourLeft = 0x2BB870, kLeft = 0x2BB890, kColourRight = 0x2BB898, kRight = 0x2BB8B8, kPacket = 0x2BB8C0;
  constexpr std::uint32_t kBarColour = 0x80614600;
  if (value > 0xFE) value = 0xFE;   // mode 0 clamps the pressure
  const int reach = value * 0x176 / 0xFF;
  kit.spriteWidth(kBar, 0xB1, 0x79, 0x6D, reach + 8, kBarColour);
  kit.sprite(kKnob, 0xB2, reach + 0x80, 0x6D, 0xFFFFFF, 1, kBarColour);
  kit.sprite(kLeft, 0xAC, 0x78, 0x6C, 0xFFFFFF, 1, kit.colour(kColourLeft, 0xFB));
  kit.sprite(kRight, 0xAD, 0x1F8, 0x6C, 0xFFFFFF, 1, kit.colour(kColourRight, 0xFB));
  kit.directPacket(kPacket, 0x258350, {0x14, 0, 0, 0});
}

void leaderLines(MenuKit& kit, const Page& p) {
  if ((p.rec(kFlags) & (kFlagDigital | kFlagAnalog)) == 0) return;
  const std::uint32_t table = leaderTable(p);
  if (table == 0) return;
  for (std::uint32_t entry = kLineTables + kit.exeWord(table + p.rec(kShown) * 4); static_cast<std::uint16_t>(kit.exeHalf(entry)) != kLinesEnd; entry += kEntryBytes) leaderEntry(kit, p, entry);
}

void page(MenuKit& kit, const Page& p) {
  // 0x2BAE68: the type shown, and the pad's name (by the pad's type: a type outside the table, which the set-up never finds on the reference machine, reads nothing here).
  if (asInt(p.rec(kShown)) >= 0) kit.text(kTypeTitle, 2, 500, 0x40, exeText(kit.exeWord(kTypeNames + p.rec(kShown) * 4)), kit.colour(kTypeTitleColour, 0xF8));
  const std::int32_t type = asInt(p.rec(kPadType));
  const bool known = type >= 0 && type < kPadTypes;
  const std::uint32_t nameColour = kit.colour(kPadNameColour, 0xFB);
  if (known) {
    const std::uint32_t name = kPadNames + static_cast<std::uint32_t>(type) * kPadNameStride;
    kit.text(kPadName, 7, asInt(kit.exeWord(name)), asInt(kit.exeWord(name + 4)), exeText(kit.exeWord(name + 8)), nameColour);
  }
  race::helper(kit, kGlow, 0x25A110, {0x140, 0xB4, 0x140, 0xE0});   // the oval: darkens the page from the outside in (the later calls end up under it: the chain draws the last call first)
  for (int y = 0; y < 0x1C0; y += 4) {
    const std::uint32_t c0 = kit.colour(kScanColour0, 0x80);
    const std::uint32_t c1 = kit.colour(kScanColour1, 0x80);
    gradientLine(kit, kScan, 0, y, 0x280, y, c0, c1, 0xFFFFFF);
  }
  if (known) padPicture(kit, kPictureOfType[type], 0x808080u | (p.rec(kAlpha) << 24));
  // The page then writes a sprite packet inline and kicks it (`0x21FCE8`): the flat teal under everything else.
  namespace fill = view::page_fill_packet;
  kit.directPacket(kTealCallSite, fill::kKind, {kTealX | kTealY << 16, kTealWidth | kTealHeight << 16, kTealColour, kTealDepth});
}

}  // namespace kamata::ui::menu::controller_page::detail
