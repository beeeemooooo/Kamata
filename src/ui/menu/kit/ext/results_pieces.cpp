#include "ui/menu/kit/ext/results_pieces.h"

#include "core/convert.h"
#include "ui/menu/kit/ext/course_pictures.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::results {

namespace {

constexpr std::uint32_t kClassNames = 0x305558;   // the class names (a text word per class)

std::int32_t f2i(float v) { return core::softFloatToInt32(v); }
int signedByte(int v) { return static_cast<std::int8_t>(v & 0xFF); }

}  // namespace

void classBox(MenuKit& kit, std::int32_t classWord, Site lineSite) {
  const std::uint32_t boxColour = kit.colour(0x26A9B0, 0xFB);
  const std::uint32_t plate = race::titlePlate(kit) + 1;   // K8 R7: the race's title plate, which the box shows (kit data for the builder: `extra[0]`, plate + 1)
  race::helper(kit, 0x26A9CC, 0x252CC0, {0x10F, 0x78, 10, 0, 0, boxColour}).extra[0] = plate;   // the box (inline packet, not logged; site: its kick's)
  race::send(kit, 0x26A9EC, race::kSendPlate, plate);
  const std::uint32_t className = exeText(kit.exeWord(kClassNames + static_cast<std::uint32_t>(classWord) * 4));
  const int classWidth = kit.textWidth(0x26AA24, 0x13, className);
  kit.text(0x26AA50, 0x13, 0x140 - classWidth / 2, 0x26, className, 0x80E0E0E0);
  race::send(kit, 0x26AA68, race::kSendPacket0 + 4 * 3);
  const std::uint32_t a = kit.colour(0x26AA78, 0xF3), b = kit.colour(0x26AA84, 0xF3);
  gradientLine(kit, lineSite, 0x50, 0x23, 0x230, 0x23, a, b, 0xFFFFFF);   // the line's site is the caller's (W9: inside 0x26B3B0's code; W25: inside 0x2706E0's)
}

void choiceList(MenuKit& kit, const std::array<std::int32_t, 4>& ids, const std::array<std::uint32_t, 4>& texts) {
  if (ids[1] == -1 && ids[2] == -1 && ids[3] == -1) hintSet(kit, 0x26AB20, 0xB);
  else hintSet(kit, 0x26AB30, 8);
  const std::int32_t selected = static_cast<std::int32_t>(kit.word(word::kSelV));
  int y = 200, y2 = 0x66;
  for (int i = 0; i < 4; ++i) {
    const int at = i < 2 ? y2 : y;
    const std::uint32_t colour = kit.colour(0x26AC0C, selected == ids[static_cast<std::size_t>(i)] ? 0xE8 : 0xEB);
    kit.text(0x26AC2C, 0x13, 0x2E, at, texts[static_cast<std::size_t>(i)], colour);
    y += 0x1C;
    y2 += 0x1C;
  }
  race::send(kit, 0x26AC5C, race::kSendPacket0 + 4 * 3);   // K8 R7: the sends that close the list's batches (not logged)
  kit.word(word::kCounter) += 1;
  int index = 0;
  if (selected != ids[0]) {
    do {
      ++index;
      if (selected == ids[static_cast<std::size_t>(index)]) break;
    } while (index < 3);
  }
  const int base = index * 0x1C;
  const int rowY = index < 2 ? base + 0x66 : base + 200;
  kit.sprite(0x26AD04, 0xAA, 0xC, rowY, 0xFFFFFF, 1, kit.colour(0x26ACE4, 0xEB));
  kit.colourSave(0x26AD10, 4, 0xEB);
  const int counter = static_cast<int>(kit.word(word::kCounter));
  kit.colourFade(0x26AD40, 0xEB, signedByte(f2i(127.0f - kit.gauge(0x26AD20, counter, 0x12, 0x7F))));
  const int width = kit.textWidth(0x26AD54, 0x13, texts[static_cast<std::size_t>(index)]);
  const int eased = f2i(kit.gauge(0x26AD64, counter, 0x12, width));
  const int barY = index < 2 ? base + 0x62 : base + 0xC4;
  const std::uint32_t barColour = kit.colour(0x26AD80, 0xEB);
  kit.spriteWidth(0x26AD9C, 0xA6, 0x23, barY, eased + 0xC, barColour);
  const std::uint32_t endColour = kit.colour(0x26ADA4, 0xEB);
  kit.sprite(0x26ADC4, 0xA8, eased + 0x2F, barY, 0xFFFFFF, 1, endColour);
  kit.colourRestore(0x26ADD0, 4, 0xEB);
  race::send(kit, 0x26ADE8, race::kSendPacket0);
}

// `0x277860` with the other four arguments negative: the course's picture alone, no tiles (the fifth argument is not 0).
void resultsBackdrop(MenuKit& kit, std::int32_t course) { coursePictures(kit, course, -1, -1, -1, -1); }

void confirmBox(MenuKit& kit, Site tailSite) {
  constexpr std::uint32_t kConfirmQuestion = 0x32C6A0, kTextYes = 0x333F48, kTextNo = 0x333F50, kRectResults = 0x1D6AC70;
  hintSet(kit, 0x26AE60, 8);
  const std::int32_t selected = static_cast<std::int32_t>(kit.word(word::kSelV));
  kit.text(0x26AE88, 0x12, 0x137, 0x89, exeText(kConfirmQuestion), kit.colour(0x26AE70, 0xFB));
  kit.text(0x26AEC0, 0x13, 0x16E, 0xAB, exeText(kTextYes), kit.colour(0x26AEA8, selected == 0 ? 0xF8 : 0xFB));
  kit.text(0x26AEF4, 0x13, 0x175, 0xC5, exeText(kTextNo), kit.colour(0x26AEDC, selected != 1 ? 0xFB : 0xF8));
  race::send(kit, 0x26AF14, race::kSendPacket0 + 4 * 3);
  kit.sprite(0x26AF54, 0xAA, 0x156, selected * 0x18 + 0xAB, 0xFFFFFF, 1, kit.colour(0x26AF34, 0xEB));
  race::send(kit, 0x26AF68, race::kSendPacket0);
  race::helper(kit, 0x26AF84, 0x25A110, {200, 0x78, 0x189, 0xBB});
  for (int y = 0; y < 0x1C0; y += 4) {
    const std::uint32_t a = kit.colour(0x26AF90, 0x80), b = kit.colour(0x26AF9C, 0x80);
    gradientLine(kit, 0x26AFC0, 0, y, 0x280, y, a, b, 0xFFFFFF);
  }
  kit.fill(tailSite, kRectResults, 0, 0, 0x280, 0x1C0, kit.colour(0x26AFF0, 0x81), 0xFFFFFF, 1);   // a tail call: the caller's return address is its site
}

}  // namespace kamata::ui::menu::kit::ext::results
