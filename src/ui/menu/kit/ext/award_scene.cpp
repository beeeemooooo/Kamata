#include "ui/menu/kit/ext/award_scene.h"

#include <bit>

#include "core/convert.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/runner_support.h"

namespace kamata::ui::menu::kit::ext::award {

namespace {

constexpr float kModelZ = -2000.0f, kCameraHeight = -18.0f;   // the model's and the camera's z (an immediate of each page) and the camera's height (0xC1900000)
constexpr std::uint32_t kBack = 0, kDegree = 4, kRate = 8, kHalfTurn = 12, kWholeTurn = 16, kScale = 20;   // offsets in a page's table
constexpr std::uint32_t kFadeHelper = 0x21E968, kBoxHelper = 0x252CC0;   // the fade and the box
constexpr int kBoxColour = 0xFB, kFadeTicks = 0x5A;                        // the box's colour id; the fade's length

std::uint32_t bits(float v) { return std::bit_cast<std::uint32_t>(v); }

}  // namespace

float turnOf(MenuKit& kit, const SceneLook& look, int ticks) {
  float yaw = (static_cast<float>(ticks) * kit.exeReal(look.table + kDegree)) / kit.exeReal(look.table + kRate);
  const float pi = kit.exeReal(look.table + kHalfTurn), turn = kit.exeReal(look.table + kWholeTurn);
  while (turn > 0.0f && pi < yaw) yaw = yaw - turn;
  return yaw;
}

void drawScene(MenuKit& kit, const SceneLook& look, float rise, float yaw, Site cameraSite, Site modelSite) {
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::CarCamera), cameraSite, {bits(0.0f), bits(0.0f), bits(0.0f), bits(kCameraHeight), bits((rise + kit.exeReal(look.table + kBack)) + kModelZ), 0});
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::ResultsTrophy), modelSite,
                     {static_cast<std::uint32_t>(look.model), bits(0.0f), bits(look.y), bits(kModelZ), bits(yaw), bits(kit.exeReal(look.table + kScale))});
}

void drawFade(MenuKit& kit, Site site, int t) {
  if (t < kFadeTicks) race::helper(kit, site, kFadeHelper, {0, 0, 0, static_cast<std::uint32_t>((kFadeTicks - t) * 0x7F / kFadeTicks)});
}

void drawPageTail(MenuKit& kit, const SceneLook& look, const PageTailSites& sites, const PageTailNumbers& numbers, int t) {
  kit.colourSave(sites.colourSave, 0, kBoxColour);
  const float shown = kit.gaugeEased(sites.gauge, t - numbers.boxFrom, 0x3C, 300, 0x168, 0x7F);
  kit.colourFade(sites.colourFade, kBoxColour, static_cast<std::int8_t>(core::softFloatToInt32(127.0f - shown) & 0xFF));
  const std::uint32_t boxColour = kit.colour(sites.colour, kBoxColour);
  race::helper(kit, sites.box, kBoxHelper, {0x10C, 0xA8, 0xBE, 0, 0, boxColour});
  kit.colourRestore(sites.colourRestore, 0, kBoxColour);
  race::send(kit, sites.send, race::kSendPacket0);
  const float rise = kit.gauge(sites.rise, 0x78 - t, 0xF0, numbers.riseBy);
  drawScene(kit, look, rise, turnOf(kit, look, t + numbers.turnFrom), sites.camera, sites.model);
}

}  // namespace kamata::ui::menu::kit::ext::award
