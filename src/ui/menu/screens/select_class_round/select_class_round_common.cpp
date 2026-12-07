// The helpers the class list, the round list and the course roll share (select_class_round_parts.h).
#include "ui/menu/screens/select_class_round/select_class_round_parts.h"

#include <cstring>

namespace kamata::ui::menu::class_round {

std::uint32_t bitsOf(float v) {
  std::uint32_t bits;
  std::memcpy(&bits, &v, sizeof bits);
  return bits;
}

// A text the game formats with "%s" from a pointer of a table: the pointer's string, in the pool as a format record.
std::uint32_t pointedText(MenuKit& kit, std::uint32_t format, std::uint32_t tableAddress) {
  return u1b::bufferText(kit.context().frame, format, {Arg::text(exeText(runner::tableWord(kit, tableAddress)))});
}

int recordClass(MenuKit& kit) { return static_cast<std::int16_t>(runner::prefixHalf(kit, kClassAddress)); }

// The 3D letters the game draws through `0x258CD8` are scene requests: their cursor (x, y, z) says where.
void letters(MenuKit& kit, Site site, std::uint32_t which, float x, float y, float z) {
  runner::sceneWords(kit, kSceneLetters, site, {which, bitsOf(x), bitsOf(y), bitsOf(z)});
  // The flat model's own request (K8 R4, docs/formats/MENU_MODELS.md 3 and 4): the mesh index and mode of the game's call `0x24C0D0(table, index, mode)` for each of the five sites, and the colour word the kit's table holds now.
  static const std::uint32_t meshOf[5] = {3, 3, 0, 3, 0}, modeOf[5] = {0xB300, 0xB310, 0xB300, 0xB310, 0xB300};
  runner::sceneWords(kit, kSceneMesh, site, {meshOf[which], modeOf[which], bitsOf(x), bitsOf(y), bitsOf(z), kit.state().kit.colours[0xF3]});
}

// The class's name plate, `0x24C208(0x20, x, y, 0, selection, 0x40, colour)`: sprite 0x20's cell moved down its sheet by the class's row, at full height, in the colour the call before fetched (an inline packet: the
// builder draws it, the walks compare the colour fetch).
void classPlate(MenuKit& kit, Site colourSite, int colourId, int x, int y, std::uint32_t row) {
  namespace cell = view::sprite_cell_packet;
  const std::uint32_t colour = kit.colour(colourSite, colourId);
  kit.directPacket(colourSite, cell::kKind, {kClassPlateSprite, cell::place(x, y), cell::cell(0, row, 0x40), colour});
}

// The fade of an entry that the case 2 and 3 text lines use: `127 - ease`.
int easeAlpha(MenuKit& kit, Site site, int counter) { return toInt(127.0f - kit.gaugeEased(site, counter - 0xA0, 0x3C, 0x8C, 200, 0x7F)); }

// `0x265A20`: the random course order of a class of four rounds and each course's variant. The generator is seeded from the hardware counter the game reads at `0x211A68` (an input of the menus: outside[2]).
// The order and the variants are written into the game's tables (the sixth rows `0x3053C8` and `0x305438`): the kit's outside words, which `runner::tableWord` answers those addresses from.
void shuffleCourses(MenuKit& kit) {
  auto& outside = kit.state().outside;
  outside[runner::kGameRngWord] = outside[runner::kGameRngSeedWord] & 0xFFFF;
  int pool[6] = {0, 1, 2, 3, 4, 5};
  for (std::size_t i = 0; i < 4; ++i) {
    const int left = 6 - static_cast<int>(i);
    const int pick = static_cast<int>(runner::gameRandom(kit, 0x265AA0) % static_cast<std::uint32_t>(left));
    outside[outside_word::kGpOrder + i] = asWord(pool[pick]);
    for (int j = pick; j < left - 1; ++j) pool[j] = pool[j + 1];
  }
  for (std::size_t i = 0; i < 4; ++i) {
    const std::uint32_t r = runner::gameRandom(kit, 0x265B10);
    const std::uint32_t course = outside[outside_word::kGpOrder + i];
    const std::uint32_t count = runner::tableWord(kit, 0x30527A + course * 0x24) & 0xFF;   // a signed byte in the game; the course's number of variants
    const std::uint32_t pick = (course != 5 && count != 0) ? r % count : 0;
    outside[outside_word::kGpVariant + i] = runner::tableWord(kit, 0x30527B + pick + course * 0x24) & 0xFF;
  }
  outside[outside_word::kGpShuffled] = 1;
}

}  // namespace kamata::ui::menu::class_round
