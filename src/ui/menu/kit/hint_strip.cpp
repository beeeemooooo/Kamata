// The button-hint strip `0x2C09B8` (docs/status/k8/k3.md), written from what the game's function does. The strip is drawn by the picture (`0x24C5A8`) before the screen's own drawing: it keeps its set, fades the
// old set out and the new one in (an animation entry that counts -8 to 8: 17 steps, the set changes at the middle), and draws the glyph sprites, labels and separator lines of the set on screen, as the game does with its 18-case switch. The
// sprite ids come from `KitTables::hintSprites` (the game's table at 0x316B00), the label texts are the executable's (tagged references), nothing else of the game's data is held here.
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

namespace {

using view::MenuPrimitive;

constexpr std::uint32_t kMenuHandler = 0x50001;   // the flow's handler word while a menu is the handler: row 0 of the table, font 3
constexpr std::uint32_t kRowBase = 0x316B00;      // the game's address of the sprite table (the strip record keeps the row's address)
constexpr std::uint32_t kRowBytes = 0x24;
constexpr std::uint32_t kControllerWithGlyphs = 3;
constexpr std::int32_t kAnimDone = 2, kAnimRunning = 1;
constexpr std::uint32_t kFlagSetUp = 1, kFlagRunning = 2, kFlagFinished = 4, kFlagReverse = 8;

// Texts the strip draws (addresses in the executable) and the places the game draws them.
constexpr std::uint32_t kTextSelect = 0x3302E0, kTextDirections = 0x3302F0, kTextLabelA = 0x330328, kTextLabelB = 0x330338, kTextLabelC = 0x330350, kTextNext = 0x3349B8;
constexpr int kSpriteY = 0x1A7, kTextY = 0x1A8, kLineTop = 0x1A6, kLineBottom = 0x1B4;
constexpr std::uint32_t kStaticTint = 0x80181818, kStaticLine = 0x80000000, kTintBase = 0x181818;

// Sites inside the strip's own helpers (the trace's `ra`): the glyph handlers' sprites, the lines' first quad, the labels' sprites.
constexpr Site kGlyphKind0[3] = {0x2C04C0, 0x2C04E4, 0x2C0508};
constexpr Site kGlyphKind1[3] = {0x2C055C, 0x2C0580, 0x2C05A4};
constexpr Site kGlyphKind3[7] = {0x2C062C, 0x2C0650, 0x2C0674, 0x2C0698, 0x2C06BC, 0x2C06E0, 0x2C0704};
constexpr Site kGlyphKind4 = 0x2C0758;
constexpr Site kLineInner = 0x2C0420;
constexpr Site kLabelSpriteFlagged = 0x2C07FC, kLabelSprite = 0x2C0844;
constexpr Site kLabel2SpriteFlagged = 0x2C08E0, kLabel2Sprite = 0x2C0908;
constexpr Site kPacketA = 0x2C0D80, kPacketB = 0x2C0D88;   // `0x2583A0(7)` and `0x2583A0(1)`: the picture's closing packets in row 1 (not logged by the oracle)
constexpr std::uint32_t kPacketKind = 0x2583A0;

// The animation entry (`0x2B6678` set-up, `0x2B6720` start, `0x2B69E8` state, `0x2B6AC0` step), entry 0.
std::int32_t animState(const HintStrip& s) {
  if ((s.animFlags & kFlagFinished) != 0) return kAnimDone;
  if ((s.animFlags & kFlagRunning) != 0) return kAnimRunning;
  return (s.animFlags & kFlagSetUp) != 0 ? 0 : -1;
}

void animStart(HintStrip& s) {
  if ((s.animFlags & kFlagSetUp) == 0) return;
  s.animFlags &= ~kFlagFinished;
  if ((s.animFlags & kFlagReverse) != 0) {
    s.animStep = -s.animStep;
    s.animStart = (s.animMax - s.animStart) + s.animMin;
    s.animFlags &= ~kFlagReverse;
  }
  s.animFlags |= kFlagRunning;
  s.animPosition = s.animStart;
}

void animStep(HintStrip& s) {
  if ((s.animFlags & kFlagSetUp) == 0 || (s.animFlags & kFlagRunning) == 0) return;
  s.animPosition += s.animStep;
  if (s.animPosition >= s.animMin && s.animPosition <= s.animMax) return;
  const std::uint32_t before = s.animFlags;
  s.animFlags = before & ~kFlagRunning;
  if ((before & kFlagReverse) == 0) {
    s.animFlags |= kFlagFinished;
  } else {
    s.animFlags = before & ~(kFlagRunning | kFlagReverse);
    s.animStep = -s.animStep;
    s.animStart = (s.animMax - s.animStart) + s.animMin;   // the game's word 0x1DABEC8 (not the position)
  }
}

// One drawing of the strip: the glyphs (`0x2C0458`), separator lines (`0x2C03E8`), the labels (`0x2C07A0`, `0x2C08A0`). `ret` is the return address of the game's call of the helper: the helper's last call is a tail call
// and keeps it.
class Drawing {
 public:
  Drawing(MenuKit& kit, const HintStrip& s) : kit_(kit), s_(s), ids_(kit.context().tables.hintSprites[s.row & 1]) {}

  void glyphs(int x, int kind, Site ret) {
    const int x0 = x - 40;
    switch (kind) {
      case 0:
        sprite(ids_[1], x0, kGlyphKind0[0]);
        sprite(ids_[8], x0 + 15, kGlyphKind0[1]);
        sprite(ids_[0], x0 + 30, kGlyphKind0[2]);
        text(x0 + 50, kTextY, kTextSelect, ret);
        break;
      case 1:
        sprite(ids_[2], x0, kGlyphKind1[0]);
        sprite(ids_[8], x0 + 15, kGlyphKind1[1]);
        sprite(ids_[3], x0 + 30, kGlyphKind1[2]);
        text(x0 + 50, kTextY, kTextSelect, ret);
        break;
      case 2:
        if (s_.controllerFlag == 0) text(x0, kSpriteY, kTextDirections, ret);
        break;
      case 3: {
        constexpr int kOffsets[7] = {0, 15, 30, 45, 60, 75, 90};
        const std::uint32_t order[7] = {ids_[2], ids_[8], ids_[3], ids_[8], ids_[1], ids_[8], ids_[0]};
        for (int i = 0; i < 7; ++i) sprite(order[i], x0 + kOffsets[i], kGlyphKind3[i]);
        text(x0 + 110, kTextY, kTextSelect, ret);
        break;
      }
      case 4:
        sprite(ids_[3], x0, kGlyphKind4);
        text(x0 + 15, kTextY, kTextNext, ret);
        break;
      default:
        break;
    }
  }

  void line(int x, Site ret) {
    const int x0 = x - 40;
    gradientLine(kit_, kLineInner, x0, kLineTop, x0, kLineBottom, s_.lineColour, s_.lineColour, 0xFFFFFF);
    gradientLine(kit_, ret, x0 + 1, kLineTop, x0 + 1, kLineBottom, s_.lineColour, s_.lineColour, 0xFFFFFF);
  }

  void label(int x, int kind, Site ret) {
    const int x0 = x - 40;
    if (kind == 0) {
      if (s_.controllerFlag == 0) sprite(ids_[5], x0, kLabelSprite);
      else sprite(ids_[6], x0, kLabelSpriteFlagged);
      text(x0 + 16, kTextY, kTextLabelA, ret);
    } else if (kind == 1) {
      text(x0, kTextY, kTextLabelB, ret);
    }
  }

  void label2(int x, Site ret) {
    const int x0 = x - 40;
    if (s_.controllerFlag != 0) sprite(ids_[7], x0, kLabel2SpriteFlagged);
    else sprite(ids_[4], x0, kLabel2Sprite);
    text(x0 + 16, kTextY, kTextLabelC, ret);
  }

 private:
  void sprite(std::uint32_t id, int x, Site site) { kit_.sprite(site, static_cast<int>(id), x, kSpriteY, 0xFFFFFF, 1, s_.tint); }
  void text(int x, int y, std::uint32_t address, Site site) { kit_.text(site, static_cast<int>(s_.font), x, y, exeText(address), s_.tint); }

  MenuKit& kit_;
  const HintStrip& s_;
  const std::array<std::uint32_t, 9>& ids_;
};

// The switch of `0x2C09B8` on the set on screen: each case is the game's own sequence of helper calls with the return address of each call.
void drawSet(Drawing& d, std::uint32_t set) {
  switch (set) {
    case 1:
    case 2:
      d.glyphs(86, set == 1 ? 0 : 1, 0x2C0B44);
      d.line(206, 0x2C0B4C);
      d.label(216, 0, 0x2C0B58);
      d.line(340, 0x2C0B60);
      d.label2(350, 0x2C0B68);
      break;
    case 3:
      d.glyphs(86, 2, 0x2C0B7C);
      d.line(266, 0x2C0B84);
      d.label(276, 1, 0x2C0BEC);
      break;
    case 4:
      d.glyphs(86, 0, 0x2C0B98);
      d.line(206, 0x2C0BA0);
      d.label(216, 1, 0x2C0BEC);
      break;
    case 5:
      d.glyphs(86, 0, 0x2C0BB4);
      d.line(206, 0x2C0BBC);
      d.label(216, 1, 0x2C0BC8);
      d.line(390, 0x2C0BD0);
      d.label2(400, 0x2C0BD8);
      break;
    case 6:
      d.label(86, 1, 0x2C0BEC);
      break;
    case 7:
    case 8:
      d.glyphs(86, set == 7 ? 0 : 1, set == 7 ? 0x2C0C00 : 0x2C0C1C);
      d.line(206, set == 7 ? 0x2C0C08 : 0x2C0C24);
      d.label(216, 0, 0x2C0D08);
      break;
    case 9:
      d.glyphs(86, 3, 0x2C0C38);
      break;
    case 10:
      d.glyphs(86, 3, 0x2C0C4C);
      d.line(266, 0x2C0C54);
      d.label(276, 0, 0x2C0C60);
      d.line(400, 0x2C0C68);
      d.label2(410, 0x2C0C70);
      break;
    case 11:
      d.label(86, 0, 0x2C0D08);
      break;
    case 12:
      d.label(86, 0, 0x2C0C8C);
      d.line(210, 0x2C0C94);
      d.label2(220, 0x2C0C9C);
      break;
    case 13:
    case 15:
      d.glyphs(86, set == 13 ? 0 : 1, 0x2C0CD0);
      d.line(206, 0x2C0CD8);
      d.label2(216, 0x2C0CE0);
      break;
    case 14:
      d.label2(86, 0x2C0CB8);
      break;
    case 16:
      d.glyphs(86, 3, 0x2C0CF4);
      d.line(266, 0x2C0CFC);
      d.label(276, 0, 0x2C0D08);
      break;
    case 17:
      d.glyphs(86, 3, 0x2C0D1C);
      d.line(266, 0x2C0D24);
      d.label2(276, 0x2C0D2C);
      break;
    case 18:
      d.glyphs(86, 4, 0x2C0D40);
      d.line(160, 0x2C0D48);
      d.label(170, 0, 0x2C0D54);
      d.line(294, 0x2C0D5C);
      d.label2(304, 0x2C0D64);
      break;
    default:
      break;   // set 0 and anything above 18: nothing drawn
  }
}

}  // namespace

void MenuKit::hintPort(int port) { state_.kit.strip.wantedPort = static_cast<std::uint32_t>(port); }

void MenuKit::hintStripTableStep() { animStep(state_.kit.strip); }

void MenuKit::hintStrip() {
  HintStrip& s = state_.kit.strip;
  stripRan_ = true;
  if (state_.outside[outside_word::kFlowHandler] == kMenuHandler) {
    s.font = 3;
    s.row = 0;
  } else {
    s.font = 0xF;
    s.row = 1;
  }
  if (s.wanted != s.lastWanted) {
    s.lastWanted = s.wanted;
    animStart(s);
  }
  s.rowAddress = kRowBase + s.row * kRowBytes;
  if (animState(s) == kAnimRunning) {
    const std::int32_t position = s.animPosition;
    const std::uint32_t magnitude = static_cast<std::uint32_t>(position < 0 ? -position : position);
    s.lineColour = magnitude << 28;
    s.tint = (magnitude << 28) | kTintBase;
    if (position == 0) {
      s.shown = s.lastWanted;
      s.port = s.wantedPort;
    }
  } else {
    s.lineColour = kStaticLine;
    s.tint = kStaticTint;
  }
  // [the port is masked to 0 or 1; the game reads whatever word the index names]
  s.controllerFlag = pads_.pad[s.port & 1].controllerType == kControllerWithGlyphs ? 1 : 0;
  animStep(s);

  Drawing drawing(*this, s);
  drawSet(drawing, s.shown);
  if (s.row == 1) {
    directPacket(kPacketA, kPacketKind, {7, 0, 0, 0});
    directPacket(kPacketB, kPacketKind, {1, 0, 0, 0});
  }
}

}  // namespace kamata::ui::menu
