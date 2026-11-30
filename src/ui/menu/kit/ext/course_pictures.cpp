#include "ui/menu/kit/ext/course_pictures.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"

namespace kamata::ui::menu::kit::ext {

namespace {

// The call sites inside 0x277860 (the jal's address plus 8, from the disassembly).
constexpr Site kBandPacket = 0x2778B4, kBandColourA = 0x2778C0, kBandColourB = 0x2778CC, kBandLine = 0x2778F0;
constexpr Site kGaugeA = 0x277920, kSpriteA = 0x277978, kSendA0 = 0x2779B4, kSendA1 = 0x2779DC;
constexpr Site kGaugeB = 0x2779FC, kSpriteB = 0x277A54, kSendB0 = 0x277A90, kSendB1 = 0x277AB8;
constexpr Site kGaugeC = 0x277AD8, kSpriteC = 0x277B14, kSendC0 = 0x277B58, kSendC1 = 0x277B80;
constexpr Site kGaugeD = 0x277BA0, kSpriteD = 0x277BE4, kSendD0 = 0x277C28, kSendD1 = 0x277C50;
constexpr Site kWashColour = 0x277C7C, kWashFill = 0x277C94, kTile = 0x277D1C;

constexpr std::uint32_t kBandHelper = 0x25A110;
constexpr std::uint32_t kWashRect = 0x1D6AC90;   // the rectangle the game writes into its own buffer before the fill
constexpr int kBandColour = 0x80, kWashColourId = 0x81;
constexpr int kFade = 0x14;   // the pictures' cross-fade steps (the gauge's maximum)
constexpr std::uint32_t kCourseSlots = 0x1E30798;   // the course file's texture slots (4 bytes each): the course n at +7 + n, the time of day n at +14 + n

int mod7(std::int32_t v) { return v % 7; }
std::uint32_t tinted(int alpha) { return (static_cast<std::uint32_t>(alpha) << 24) | 0x808080u; }

// The picture drawn with its two sends: a sprite of the pack and the texture batch closed twice (the original's two sends of the same slot).
void draw(MenuKit& kit, Site sprite, Site sendA, Site sendB, int id, int x, int y, int alpha, std::uint32_t slot) {
  kit.sprite(sprite, id, x, y, 0xFFFFFF, 1, tinted(alpha));
  race::send(kit, sendA, slot);
  race::send(kit, sendB, slot);
}

}  // namespace

void coursePictures(MenuKit& kit, std::int32_t courseA, std::int32_t courseB, std::int32_t timeA, std::int32_t timeB, std::int32_t withoutTiles) {
  const int counter = static_cast<std::int32_t>(kit.word(word::kCounter));
  race::helper(kit, kBandPacket, kBandHelper, {0xF6, 0xA8, 0x1A3, 0xCE});
  for (int y = 0; y < 0x1C0; y += 4) {
    const std::uint32_t a = kit.colour(kBandColourA, kBandColour);
    const std::uint32_t b = kit.colour(kBandColourB, kBandColour);
    gradientLine(kit, kBandLine, 0, y, 0x280, y, a, b, 0xFFFFFF);
  }
  if (courseA >= 0) {
    int alpha = 0x33;
    if (courseB >= 0) alpha = static_cast<int>(kit.gauge(kGaugeA, counter, kFade, 0x33));
    if (alpha != 0) {
      const int n = mod7(courseA);
      draw(kit, kSpriteA, kSendA0, kSendA1, n + 0x22, 0xE0, 0x46, alpha, kCourseSlots + static_cast<std::uint32_t>(n + 7) * 4u);
    }
  }
  if (courseB >= 0) {
    const int alpha = static_cast<int>(51.0f - kit.gauge(kGaugeB, counter, kFade, 0x33));
    if (alpha != 0) {
      const int n = mod7(courseB);
      draw(kit, kSpriteB, kSendB0, kSendB1, n + 0x22, 0xE0, 0x46, alpha, kCourseSlots + static_cast<std::uint32_t>(n + 7) * 4u);
    }
  }
  if (timeA >= 0) {
    const int alpha = static_cast<int>(kit.gauge(kGaugeC, counter, kFade, 0x50));
    if (alpha != 0) {
      const int n = mod7(timeA);
      draw(kit, kSpriteC, kSendC0, kSendC1, 0x29, 0, 0, alpha, kCourseSlots + static_cast<std::uint32_t>(n + 14) * 4u);
    }
  }
  if (timeB >= 0) {
    const int alpha = static_cast<int>(80.0f - kit.gauge(kGaugeD, counter, kFade, 0x50));
    if (alpha != 0) {
      const int n = mod7(timeB);
      draw(kit, kSpriteD, kSendD0, kSendD1, 0x29, 0, 0, alpha, kCourseSlots + static_cast<std::uint32_t>(n + 14) * 4u);
    }
  }
  const std::uint32_t wash = kit.colour(kWashColour, kWashColourId);
  kit.fill(kWashFill, kWashRect, 0, 0, 0x280, 0x1C0, wash, 0xFFFFFF, 1);
  if (withoutTiles == 0) {
    const int frame = static_cast<std::int32_t>(kit.word(word::kFrame));
    for (int column = 0, base = 0; column < 10; ++column, base = column * 10) {
      for (int row = 0; row < 8; ++row) {
        const int v = frame / 2 + base + row;
        const int quarter = (v >= 0 ? v : v + 3) >> 2;
        kit.sprite(kTile, v - quarter * 4 + 0x74, column << 6, row << 6, 0xFFFFFF, 1, 0x80808080u);
      }
    }
  }
}

}  // namespace kamata::ui::menu::kit::ext
