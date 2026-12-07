#include "ui/menu/screens/pause_game/pause_game_parts.h"

namespace kamata::ui::menu {

using core::RaceMode;
namespace race = kit::ext::race;
using namespace pause_game;

namespace {

// A results handler's picture runs the hint strip, whose `0x2B6AC0` steps the whole animation table (not logged), so this pool's entry 5 moves once on a tick the strip ran: the strip's step comes before the lap list
// reads the entry (walk W64, the Time Attack results after a retire; register D1771, extended).
void stripStepsEntry5(MenuKit& kit, Pause& p) {
  if (kit.stripRanThisTick()) race::animationAdvance(p.anim);
}

}  // namespace

MenuResult stepPauseGame(MenuKit& kit, std::size_t row) {
  MenuState& state = kit.state();
  Pause p{kit, state.screen[row].data(), row, {}};
  p.anim = race::animationOf(&p.w[kAnimation]);
  p.mode = asInt(state.outside[kOutsideMode]);
  p.port = asInt(state.outside[kOutsidePort]);
  readItems(p);
  const std::uint32_t lettersModel = state.outside[kOutsideLetters];

  race::helper(kit, 0x25CF5C, kHelperDrawState, {0, 0, 1, 1, 0, 0, 0});
  kit.drawState(0x25CF84, {1, 6, 0x40, 1, 0, 0, 1, 2});

  switch (p.state()) {
    case kStateOpening:
      kit.sound(0x25D08C, SoundFn::Cue, {0xB, 0xFFFF, 3});
      p.cursor() = 0;
      p.state() += 1;
      p.counter() = 0;
      p.timer() = 0;
      break;
    case kStateClosing:
      race::helper(kit, 0x25D0E0, kHelperFade, {0, 0, 0, asWord((asInt(p.timer()) * 0x7F) / 0x3C)});
      p.timer() += 1;
      if (p.timer() == 0x3C) {
        p.state() = kStateOpening;
        p.result = 2;
        p.timer() = 0;
      }
      stateList(p, lettersModel);
      break;
    case kStateList:
      stateList(p, lettersModel);
      break;
    case kStateRetireFade:
      if (p.is(RaceMode::FreeRun) || p.is(RaceMode::TwoPlayers)) {
        const MenuResult handled = stateRetireResults(p);
        if (handled.kind == MenuResultKind::Unported) return handled;
        stripStepsEntry5(kit, p);
      } else {
        stateRetireFade(p);
      }
      break;
    case kStateSound:
      stateSound(p);
      p.counter() += 1;
      break;
    case kStateRetirePage:
      if (!p.is(RaceMode::GrandPrix)) {
        const MenuResult handled = retireResultsHandler(p);
        if (handled.kind == MenuResultKind::Unported) return handled;
        stripStepsEntry5(kit, p);
      }
      stateRetirePage(p);
      break;
    case kStateLeave:
      stateLeave(p);
      break;
    default:   // the game's switch has no case for the other state words (5 to 9, 11 to 19, above 20): no state of the pause's writes one; the jump table's default is the tail that counts the tick (as the sound page's)
      p.counter() += 1;
      break;
  }
  race::storeAnimation(p.anim, &p.w[kAnimation]);

  // The epilog: the tail packet and its kick (the end of the oracle's scope), the result, and the result helper for a pause that ends.
  kit.directPacket(0x25F7DC, 0x8004, {});
  if (p.result == 1) p.result = asInt(p.state()) + 6;
  if (p.result == 2 || p.result == 4 || p.result == 5) race::helper(kit, 0x25F820, kHelperResult, {});
  MenuResult out;
  out.kind = (p.result == 0 || p.result == 2 || p.result == 4 || p.result == 5) ? MenuResultKind::Exit : MenuResultKind::Stay;
  out.code = asWord(p.result);
  return out;
}

}  // namespace kamata::ui::menu
