#include "ui/menu/screens/vs_state_00/vs_state_00.h"

#include "ui/menu/kit/ext/prelude.h"
#include "ui/menu/kit/ext/vs_names.h"
#include "ui/menu/kit/ext/vs_profile.h"
#include "ui/menu/screens/vs_entry/vs_pool.h"

namespace kamata::ui::menu {

namespace vs = kit::ext::vs;

namespace {

constexpr Site kLayoutBlock = 0x2B1D64;   // `0x250848(*0x1E30704)` (the trace's `ra`, probe p5)


// The first half of VS00, once per game run (the word `0x334688` is never cleared): the rules' defaults and both players' profiles, the career's when the record holds an entry and the preset's else.
void setUp(MenuKit& kit, vs::Pool& pool) {
  vs::setByte(pool, vs::kClassChoice, 1);
  vs::setByte(pool, vs::kPlainLaps, 3);
  vs::setByte(pool, vs::kClassCourse, 2);
  vs::setByte(pool, vs::kState, 0);
  vs::setWord(pool, vs::kAnswer, 0);
  vs::setWord(pool, vs::kRuleListLast, 0);
  vs::setByte(pool, vs::kRules, 0);
  vs::setByte(pool, vs::kPlainCourse, 0);
  vs::setByte(pool, vs::kPlainChoice, 1);
  for (int player = 0; player < 2; ++player) {
    if (!entryExists(kit.record())) vs::defaultProfile(kit, pool, player);
    else vs::copyProfile(pool, player, kit.record());
  }
  // (then `0x22C298`: the library's car tables reset, not logged)
}

}  // namespace

// 0x2B1C88. The word `0x334688`: 0 the set-up, then 1 for good; the second half draws nothing and moves on to the first rule page (state 1).
MenuResult stepVsState00(MenuKit& kit, std::size_t row) {
  (void)row;
  vs::Pool& pool = vs::poolOf(kit.state());
  std::uint32_t& step = vs::frameWord(pool, vs::frame_word::kSetUpStep);
  MenuResult result;
  if (step == 0) {
    setUp(kit, pool);
    step = 1;
  } else if (step != 1) {
    return result;
  }
  // (`0x2225B0`: the turntable's handles reset, not logged)
  kit.hintPort(0);
  vs::setByte(pool, vs::kStripSet, 0);
  kit.word(word::kPrelude) = kPreludeNone;
  kit.layoutBlock(kLayoutBlock, kit.state().outside[outside_word::kLayoutVs]);
  vs::setByte(pool, vs::kBackdrop, vs::kBackdropRules);
  vs::setByte(pool, vs::kNextState, 1);
  result.code = vs::kNext;
  return result;
}

}  // namespace kamata::ui::menu
