#include "ui/menu/kit/ext/runner_flow.h"

#include "ui/menu/kit/ext/runner_support.h"

namespace kamata::ui::menu::kit::ext::runner {

namespace {

constexpr std::size_t kCueCounterWord = blockIndex(0x1E30858);
constexpr std::uint32_t kTypeFlag = 0x1E2D17E, kWonCars = 0x1E2D1C8 + 0x12;   // the record's second-flag byte and the cars the extra modes give (eight bytes)

}  // namespace

void selectCue(MenuKit& kit, const CueSites& sites, std::uint32_t soundId, int at, std::uint32_t stateBelow) {
  std::uint32_t& cue = kit.word(kCueCounterWord);
  ++cue;
  if (static_cast<int>(cue) == at && kit.word(word::kState) < stateBelow) {
    kit.sound(sites.head, SoundFn::Fn2A0898, {});
    kit.sound(sites.sound, SoundFn::SoundStart, {static_cast<std::int32_t>(soundId), 0xFFFF, 3});
  }
}

void finishCarSelect(MenuKit& kit, Site layoutSite, std::size_t layoutWord) {
  kit.layoutBlock(layoutSite, kit.state().outside[layoutWord]);
  kit.word(word::kFlag) = 0;
  kit.word(word::kSelHPrev) = kit.word(word::kSelH);
  kit.word(word::kCounter) = 0;
}

void restoreMenuMusic(MenuKit& kit, Site query, Site start) {
  if (kit.sound(query, SoundFn::MusicQuery, {}) != kMenuMusicTrack) kit.sound(start, SoundFn::MusicStart, {kMenuMusicTrack, 0});
}

std::uint32_t courseKinds(MenuKit& kit) {
  const SlotBytes slot(kit);
  std::uint32_t kinds = 1;
  if (slot.at(kTypeFlag) > 1) kinds = 2;
  for (std::uint32_t k = 0; k < 8; ++k)
    if (static_cast<std::int8_t>(slot.at(kWonCars + k)) > 0) kinds = 3;
  return kinds;
}

}  // namespace kamata::ui::menu::kit::ext::runner
