#include "ui/menu/kit/menu_state.h"

#include "core/hash.h"
#include "core/value_hash.h"

namespace kamata::ui::menu {

namespace {

template <class Array>
std::uint64_t mixWords(std::uint64_t h, const Array& words) {
  for (const std::uint32_t w : words) h = core::mixValue(h, w);
  return h;
}

std::uint64_t mixStrip(std::uint64_t h, const HintStrip& strip) {
  const auto& [shown, lastWanted, wanted, port, wantedPort, controllerFlag, tint, lineColour, row, rowAddress, font, animFlags, animPosition, animStart, animStep, animMin, animMax] = strip;
  for (const std::uint32_t w : {shown, lastWanted, wanted, port, wantedPort, controllerFlag, tint, lineColour, row, rowAddress, font, animFlags}) h = core::mixValue(h, w);
  for (const std::int32_t w : {animPosition, animStart, animStep, animMin, animMax}) h = core::mixValue(h, w);
  return h;
}

std::uint64_t mixInfo(std::uint64_t h, const InfoLine& info) {
  for (const std::uint16_t g : info.glyphs) h = core::mixValue(h, g);
  h = core::mixValue(h, info.cursor);
  for (const std::uint16_t w : {info.typed, info.entry, info.state, info.speed, info.lineOffset, info.pageEnd, info.lastId, info.x, info.y, info.reserved, info.mirror}) h = core::mixValue(h, w);
  return core::mixValue(h, info.colour);
}

}  // namespace

std::uint64_t hashMenuState(const MenuState& state) {
  const auto& [block, outside, kit, screen, race] = state;
  const auto& [colours, slots, pastTable, fadeIn, fadeOut, strip, layoutBlock, info, courseCardCut, courseCardFade] = kit;
  std::uint64_t h = core::kFnvOffset;
  h = mixWords(h, block);
  h = mixWords(h, outside);
  h = mixWords(h, colours);
  h = mixWords(h, slots);
  h = mixWords(h, pastTable);
  h = core::mixValue(h, fadeIn);
  h = core::mixValue(h, fadeOut);
  h = mixStrip(h, strip);
  h = core::mixValue(h, layoutBlock);
  h = mixInfo(h, info);
  h = core::mixValue(h, courseCardCut);
  h = core::mixValue(h, courseCardFade);
  for (const auto& pool : screen) h = mixWords(h, pool);
  for (const std::uint32_t w : {race.lapCount, race.lapRecordCount, race.altRecordCount, race.direction, race.course, race.raceTime, race.modeSub, race.position, race.finishPosition, race.playerFigure, race.padsHeld, race.distance, race.opponent, race.modeSub2, race.player}) h = core::mixValue(h, w);
  h = mixWords(h, race.lapTimes);
  return h;
}

}  // namespace kamata::ui::menu
