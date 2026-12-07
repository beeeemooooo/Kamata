#pragma once
// What the screens before the race take from the disc and the executable (the flow's run; register D522, D801): the Namco logo's file and words, the title's words and pictures, the "Now Loading" screen's. Its own header, so that the
// screens' wiring and their pictures do not see the race's load.
#include "load/disc_game.h"

namespace kamata::host {

struct FlowData {
  load::LogoData logo;
  load::TitleData title;
  assets::LoadingArt loading;
  std::array<std::int32_t, assets::kDemoRampWords> demoRamps{};   // the demo selector's table
  std::array<std::int32_t, sim::kDemoRampGroups> demoCars{};      // the car count of the demo of each course group (its class table's count)
  std::array<std::int32_t, sim::kDemoRampGroups> previewCars{};   // the same of the music player's preview (class word 1); 0: no preview of that group
};

}  // namespace kamata::host
