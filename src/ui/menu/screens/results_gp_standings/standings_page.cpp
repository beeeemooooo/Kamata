#include "ui/menu/screens/results_gp_standings/standings_page.h"

#include <array>

#include "ui/menu/kit/ext/award_scene.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/kit/ext/results_pieces.h"

namespace kamata::ui::menu::gp_standings {

namespace award = kit::ext::award;
using kit::ext::results::choiceList;
using kit::ext::results::classBox;

namespace {

// The list the game copies onto its stack (0x32C6C0: the ids 0 and three -1, then OK and three empty texts, ten bytes a slot) and the page's information line.
constexpr std::uint32_t kPointsIds = 0x32C6C0, kPointsTexts = 0x32C6D0, kPointsInfo = 0x3E;
// The scene's table (`kit/ext/award_scene.h`): the camera's distance (gp - 0x702C), one degree, the turn's rate, pi, two pi and the trophy's scale (gp - 0x7018; gp = 0x33A670).
constexpr std::uint32_t kSceneTable = 0x333644;
constexpr std::array<std::int32_t, kClasses> kClassTrophy = {4, 0, 1, 2, 3, 5};
constexpr std::int32_t kTrophyModelFirst = 0xA;

}  // namespace

std::int32_t trophyModel(std::int32_t classWord) { return kClassTrophy.at(static_cast<std::size_t>(classWord)) + kTrophyModelFirst; }

void drawPointsPage(MenuKit& kit, std::int32_t classWord) {
  const int t = static_cast<int>(kit.word(word::kCounter));
  award::drawFade(kit, 0x26B164, t);
  hintSet(kit, 0x26B170, 0xB);
  classBox(kit, classWord, 0x26B18C);
  std::array<std::int32_t, 4> ids{};
  std::array<std::uint32_t, 4> texts{};
  for (std::uint32_t i = 0; i < 4; ++i) {
    ids[i] = static_cast<std::int32_t>(kit.exeWord(kPointsIds + i * 4));
    texts[i] = stackSlotText(kPointsTexts + i * 10, i * 10);
  }
  choiceList(kit, ids, texts);   // (it raises the counter: the page reads it again below, as the game does)
  const int after = static_cast<int>(kit.word(word::kCounter));
  kit.word(word::kTextId) = kPointsInfo;
  kit.infoLine(0x26B1A8, kPointsInfo);
  kit.picture();
  // The tail (`award::drawPageTail`) at the counter as the list left it: the box's gauge from t - 210; the camera: the eye at (0, -18, rise - 97.6) behind the trophy's z, rising by 0x96; the trophy's turn:
  // (t - 180) degrees over 1.7. The page makes no counter step of its own (the list raised it).
  constexpr award::PageTailSites kSites{0x26B1C0, 0x26B1DC, 0x26B1FC, 0x26B204, 0x26B220, 0x26B22C, 0x26B24C, 0x26B28C, 0x26B314, 0x26B380};
  const award::SceneLook look{kSceneTable, trophyModel(classWord), 0.0f};
  award::drawPageTail(kit, look, kSites, {0xD2, 0x96, -0xB4}, after);
}

}  // namespace kamata::ui::menu::gp_standings
