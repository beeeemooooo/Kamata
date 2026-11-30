#include "ui/menu/screens/results_duel/results_duel.h"

#include <array>

#include "career/rules/challenge_win.h"
#include "career/rules/history.h"
#include "ui/menu/kit/ext/award_scene.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/results_bank.h"
#include "ui/menu/kit/ext/results_history.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/results_free_run/results_free_run.h"
#include "ui/menu/screens/results_gp_round/results_gp_round.h"

namespace kamata::ui::menu {

namespace race = kit::ext::race;
namespace bank = kit::ext::bank;
namespace award = kit::ext::award;
namespace runner = kit::ext::runner;

namespace {

constexpr std::uint32_t kStateWin = 0xB, kStateScene = 0xC, kStateChoice = 0xD, kStateConfirm = 0xE, kStateLeave = 0xF;
constexpr std::uint32_t kRectResults = 0x1D6AC70, kLabels = 0x32C8B8, kHistoryCars = 0x304A48;
constexpr int kResultStay = 1, kResultRetry = 2, kResultReplay = 3, kResultLeave = 4;   // the results' answers (`0x212DA8`'s switch: 3 is the race's replay)
constexpr std::int32_t kResultsTrack = 0x15;   // the results' music
// The winner scene (`0x26D358` state 0xC): the table of six floats at gp - 0x6FF8 (the camera's distance -77.6, one degree, the rate 1.7, pi, two pi, the scale 0.72), the medal the race's loader put in slot 0
// (`0x25AA78` state 9: entry `0x286 + 2 * class`, award model 3 + the class `0x1E2D14A`) and its height (the place's y, -36).
constexpr std::uint32_t kSceneTable = 0x333678;
constexpr std::int32_t kMedalModelFirst = 3;
constexpr float kMedalY = -36.0f;
// The scene's tail (`award::drawPageTail`): the box's gauge from t - 300, the camera's rise 0x82, the turn t + 91.
constexpr award::PageTailSites kTailSites{0x26D5F0, 0x26D610, 0x26D63C, 0x26D644, 0x26D660, 0x26D66C, 0x26D680, 0x26D6E8, 0x26D76C, 0x26D7E4};
constexpr award::PageTailNumbers kTailNumbers{300, 0x82, 0x5B};

// The player won the last lap of a free-standing duel: the winner's scene is shown first.
bool winnerScene(const RaceFacts& race) {
  return race.lapCount == race.modeSub - 1 && race.padsHeld == 0 && race.finishPosition == 0;
}

std::int32_t duelClass(MenuKit& kit) { return static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14A)); }

// State 0xC's picture after the list (`0x26D358`): the fade from black over the first 90 ticks of the scene's counter (`0x1E30818`), the box through a fading colour, then the medal turning ((t + 91) degrees over
// 1.7) under a camera that rises over the first 120 ticks; the counter steps here, as the game's page does.
void drawWinnerScene(MenuKit& kit) {
  std::uint32_t& timer = kit.word(word::kTimer18);
  const int t = static_cast<int>(timer);
  award::drawFade(kit, 0x26D5E4, t);
  const award::SceneLook look{kSceneTable, kMedalModelFirst + duelClass(kit), kMedalY};
  award::drawPageTail(kit, look, kTailSites, kTailNumbers, t);
  timer += 1;
}

// 0x26D358: the page: a list of choices (the winner's page names OK and REPLAY), the confirm, the backdrop, and in state 0xC the winner's scene.
void drawPage(MenuKit& kit) {
  const RaceFacts& racef = kit.state().race;
  const std::uint32_t state = kit.word(word::kState);
  if (state == kStateWin) return;   // the original draws nothing there

  std::array<std::int32_t, 4> ids = {0, 1, -1, 2};
  // RETRY, DUEL MENU, empty, EXIT: the page copies the four labels from the executable (0x32C8B8, ten bytes apart) onto its stack.
  std::array<std::uint32_t, 4> texts = {stackCopyOfExeText(kLabels), stackCopyOfExeText(kLabels + 10), stackCopyOfExeText(kLabels + 20), stackCopyOfExeText(kLabels + 30)};
  if (winnerScene(racef)) {
    texts[0] = stackSlotText(0x333FB8, 0);
    texts[1] = stackSlotText(0x333FC0, 10);
    texts[2] = stackSlotText(kExeTextEmpty, 20);   // the copies leave the third slot empty and clear EXIT's first byte
    texts[3] = stackSlotText(kExeTextEmpty, 30);
    ids[3] = -1;
  }
  kit.infoLine(0x26D49C, kit.word(word::kTextId));
  kit.picture();
  classBox(kit, static_cast<std::int32_t>(racef.opponent) + 6, 0x26D4B8);
  if (state == kStateConfirm) {
    confirmBox(kit, 0x26D4D0);
    return;
  }
  choiceList(kit, ids, texts);
  if (racef.modeSub < racef.lapCount || racef.padsHeld == 1 || racef.finishPosition != 0) {
    race::helper(kit, 0x26D534, 0x252CC0, {0x10B, 0x11A, 0xBE, 0, 0, kit.colour(0x26D518, 0xFB)});
  }
  race::send(kit, 0x26D558, race::kSendPacket0);
  if (state == kStateScene) drawWinnerScene(kit);
  else resultsBackdrop(kit, static_cast<std::int32_t>(racef.course));
  if (racef.padsHeld == 1) kit.fill(0x26D85C, kRectResults, 0, 0, 0x280, 0x1C0, 0x80000000u, 0xFFFFFF, 0);
}

// The history entry (`0x28B990(1, opponent, result, best lap)`).
void pushDuel(MenuKit& kit, Site site, std::uint32_t result, std::int32_t detail) {
  const RaceFacts& racef = kit.state().race;
  career::Record& record = kit.record();
  race::helper(kit, site, 0x28B990, {1, racef.opponent, result, static_cast<std::uint32_t>(detail)});
  career::HistoryPush push;
  push.mode_kind = 1;
  push.mode_code = static_cast<std::uint8_t>(racef.opponent);
  push.result = static_cast<std::uint8_t>(result);
  push.detail = static_cast<std::uint32_t>(detail);
  push.car = static_cast<std::uint8_t>(kit.exeHalf(kHistoryCars + static_cast<std::uint32_t>(static_cast<std::int32_t>(record.selected_car)) * 12));
  push.course = static_cast<std::uint8_t>(racef.course);
  push.direction = static_cast<std::uint8_t>(racef.direction);
  push.time_word = career::history_time_word(kit.state().outside[outside_word::kRaceMode], racef.modeSub, 0, racef.raceTime);
  career::push_history(record, push);
}

// The opponent's records (`career::storeDuelBests`, the game's quirk): `0x27FC88` before the lap's compare, again before its store, and before the total's compare.
struct BestsSites {
  Site lapCompare;
  Site lapStore;
  Site totalCompare;
};
void storeBests(MenuKit& kit, const BestsSites& sites) {
  const RaceFacts& racef = kit.state().race;
  const std::int32_t best = race::bestLapCall(kit, sites.lapCompare);
  const career::DuelBests stored = career::storeDuelBests(kit.record(), static_cast<std::int32_t>(racef.opponent), best, racef.raceTime);
  if (stored.lapStored) race::helper(kit, sites.lapStore, 0x27FC88, {});
  race::helper(kit, sites.totalCompare, 0x27FC88, {});
}

// State 0xC's NEXT (the winner page's first choice): the history entry (a win), the award 0xB (0x1A for the fifth opponent), the opponent's win, the records, then the class's challenge won: the chances, the fifth
// challenge opened after the first four, and the sixth mode (the fifth opponent) or the opponent's car.
void recordWin(MenuKit& kit) {
  const RaceFacts& racef = kit.state().race;
  career::Record& record = kit.record();
  const std::int32_t opponent = static_cast<std::int32_t>(racef.opponent);
  pushDuel(kit, 0x26DB54, 0, race::bestLapCall(kit, 0x26DB3C));
  if (opponent < career::kFifthOpponent) race::raiseAward(kit, 0x26DB70, 0xB, opponent, 0, 0);
  else race::raiseAward(kit, 0x26DB8C, 0x1A, 0, 0, 0);
  career::addChallengeWin(record, opponent);
  storeBests(kit, {0x26DBC4, 0x26DBDC, 0x26DC00});
  if (!career::winChallengeClass(record, duelClass(kit), opponent)) return;
  race::takePoints(kit, 0x26DC64, 5);
  if (career::openLastChallenge(record)) race::raiseAward(kit, 0x26DCB8, 0x2A, 0, 0, 0);
  if (opponent == career::kFifthOpponent) {
    race::takePoints(kit, 0x26DCD0, 0xF);
    if (career::openSixthMode(record)) race::raiseAward(kit, 0x26DD00, 0x2B, 0, 0, 0);
  } else {
    career::claimChallengeCar(record, opponent);
    race::raiseAward(kit, 0x26DD30, 0x32, 0, 0, 0);
  }
}

// State 0xB of a won duel: the black screen, the results' voice bank (`0x29A0E0`), then (step 1) the scene's lights and camera (library calls) and the winner's page (state 0xC).
void stepWinnerLoad(MenuKit& kit) {
  std::uint32_t& step = kit.state().outside[outside_word::kDuelSceneLoad];
  race::helper(kit, 0x26D950, 0x21E968, {0, 0, 0, 0x80});
  if (step == 0) {
    if (bank::resultsBankLoad(kit) == 1) {
      kit.word(word::kCounter) = 0;
      step = 1;
      kit.word(word::kSubMode) = 0;
    }
  } else if (step == 1) {
    step = 0;
    kit.word(word::kState) = kStateScene;
    kit.word(word::kTextId) = 0x17;
    kit.word(word::kSubMode) = 0;
    kit.word(word::kTimer18) = 0;
  }
}

// State 0xC: the winner's page (OK, REPLAY). Its fade in starts the cue 0x2C1 and, at its end, the results' music; a decision fades out (the music's ramp too), releases the voice bank, and either records the win
// and asks SAVE? (state 0xE, OK) or asks for the race's replay (REPLAY: result 3, with the race's voices stopped and the levels raised; the replay comes back to this page).
int stepWinnerPage(MenuKit& kit) {
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& selV = kit.word(word::kSelV);
  if (sub == 0) {
    const int fade = kit.fadeInStep(0x26DA18);
    if (fade == 1) {
      sub = 1;
      if (kit.sound(0x26DA3C, SoundFn::MusicQuery, {}) != kResultsTrack) kit.sound(0x26DA50, SoundFn::MusicStart, {kResultsTrack, 0});
    } else if (fade == 2) {
      kit.sound(0x26DA64, SoundFn::SoundStart, {0x2C1, 0xFFFF, 3});
      selV = 0;
      kit.word(word::kSelH) = 0;
    }
  }
  if (sub == 1 && kit.listNav(0x26DA94, 2, 0, 0, 0)) {
    kit.word(word::kCounter) = 0;
    kit.word(word::kTextId) = selV + 0x17;
  }
  if (!(sub == 2 || (sub == 1 && kit.listConfirm(0x26DACC, 0) != 0))) return kResultStay;
  if (!kit.fadeOutStep(0x26DADC)) {
    if (sub == 1) race::helper(kit, 0x26DD54, 0x299418, {2, 0x78});   // the music's ramp fades over the page's fade
    sub = 2;
    return kResultStay;
  }
  int result = kResultStay;
  kit.sound(0x26DAEC, SoundFn::Fn2A0898, {});
  bank::resultsBankRelease(kit, 0x26DAF4);
  if (selV == 1) {
    result = kResultReplay;
    race::helper(kit, 0x26DB0C, 0x2A13A0, {});
    race::helper(kit, 0x26DB18, 0x299438, {2, 1});
  } else if (selV == 0) {
    kit.word(word::kState) = kStateConfirm;
    recordWin(kit);
  }
  sub = 0;
  return result;
}

// State 0xB: the winner's scene load when the last lap was won, else straight on to the choice (state 0xD).
void stepWin(MenuKit& kit) {
  if (winnerScene(kit.state().race)) {
    stepWinnerLoad(kit);
    return;
  }
  race::helper(kit, 0x26D9E8, 0x21E968, {0, 0, 0, 0x80});
  kit.word(word::kState) = kStateChoice;
  kit.word(word::kTextId) = 0x10;
  kit.word(word::kSubMode) = 0;
}

// The fade in of state 0xD: the history entry, the records and the award of the finished duel (a lost or abandoned one), then the page's first selection.
void stepChoiceFadeIn(MenuKit& kit, std::uint32_t& sub) {
  const RaceFacts& racef = kit.state().race;
  const int fade = kit.fadeInStep(0x26DD70);
  if (fade == 1) {
    if (racef.padsHeld == 0) {
      pushDuel(kit, 0x26DDC4, 1, race::bestLapCall(kit, 0x26DDA8));
      storeBests(kit, {0x26DDE0, 0x26DDF8, 0x26DE1C});
    } else {
      pushDuel(kit, 0x26DE64, 2, race::bestLapCall(kit, 0x26DE4C));
    }
    if (racef.opponent < 4) race::raiseAward(kit, 0x26DE88, 0xC, static_cast<std::int32_t>(racef.opponent), 0, 0);
    else race::raiseAward(kit, 0x26DEA4, 0x1B, 0, 0, 0);
    sub = 1;
  } else if (fade == 2) {
    kit.word(word::kSelV) = 2;
    kit.word(word::kSelH) = 0;
  }
}

// State 0xD: RETRY, DUEL MENU, EXIT. Returns the results' answer.
int stepChoice(MenuKit& kit) {
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& textId = kit.word(word::kTextId);
  int result = kResultStay;
  if (sub == 0) stepChoiceFadeIn(kit, sub);
  if (sub == 1 && kit.listNav(0x26DEE0, 3, 0, 0, 0)) {
    counter = 0;
    textId = selV + 0x11;
  }
  if (sub == 2 || (sub == 1 && kit.listConfirm(0x26DF1C, 0) != 0)) {
    if (!kit.fadeOutStep(0x26DF2C)) {
      sub = 2;
    } else {
      if (selV == 0) {
        result = kResultRetry;
      } else if (selV == 1) {
        kit.word(blockIndex(0x1E30870)) = selV;
        state = kStateLeave;
        result = kResultLeave;
      }
      if (selV == 2) state = kStateConfirm;
      sub = 0;
    }
  }
  return result;
}

// State 0xE: the SAVE? question. Returns the results' answer.
int stepConfirm(MenuKit& kit) {
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& textId = kit.word(word::kTextId);
  int result = kResultStay;
  if (sub == 0) {
    const int fade = kit.fadeInStep(0x26DF94);
    if (fade == 1) {
      sub = 1;
    } else if (fade == 2) {
      selV = 0;
      textId = 0x1A;
      counter = 0;
    }
  }
  if (sub == 1) {
    const bool moved = kit.listNav(0x26DFEC, 2, 0, 0, 0);
    if (moved || counter == 0x78) {
      if (moved) counter = 0;
      textId = selV + 0x1B;
    }
  }
  if (sub == 2 || (sub == 1 && kit.listConfirm(0x26E03C, 0) != 0)) {
    if (!kit.fadeOutStep(0x26E04C)) {
      sub = 2;
    } else {
      kit.word(blockIndex(0x1E30870)) = selV == 0 ? 2 : 0;
      result = kResultLeave;
      race::helper(kit, 0x26E06C, 0x2A13A0, {});
      race::helper(kit, 0x26E078, 0x299438, {2, 1});
      state = kStateLeave;
      selV = 0;
      sub = 0;
    }
  }
  return result;
}

}  // namespace

MenuResult stepResultsDuel(MenuKit& kit, std::size_t row) {
  (void)row;
  int result = kResultStay;

  switch (kit.word(word::kState)) {
    case kStateWin:
      stepWin(kit);
      break;
    case kStateScene:
      result = stepWinnerPage(kit);
      break;
    case kStateChoice:
      result = stepChoice(kit);
      break;
    case kStateConfirm:
      result = stepConfirm(kit);
      break;
    default:
      break;
  }
  drawPage(kit);
  MenuResult out;
  out.kind = result == kResultStay ? MenuResultKind::Stay : MenuResultKind::Exit;
  out.code = static_cast<std::uint32_t>(result);
  return out;
}

}  // namespace kamata::ui::menu
