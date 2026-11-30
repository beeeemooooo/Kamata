#include "ui/menu/screens/results_free_run/results_free_run.h"

#include <array>

#include "career/rules/awards.h"
#include "career/rules/history.h"
#include "core/convert.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/results_gp_round/results_gp_round.h"

namespace kamata::ui::menu {

namespace u1b = kit::ext::u1b;
namespace race = kit::ext::race;
namespace runner = kit::ext::runner;

namespace {

constexpr std::uint32_t kStateFade = 0xB, kStateChoice = 0xC, kStateConfirm = 0xD, kStateLeave = 0xE;
constexpr std::uint32_t kLabels = 0x32CA78, kLabelStride = 10;   // the page copies the four labels (RETRY, FR MENU, an empty slot, EXIT) from the executable onto its stack, ten bytes apart
constexpr std::uint32_t kHistoryCars = 0x304A48, kFigureText = 0x32CAA0, kFigureScale = 0x3336A8, kHistoryScale = 0x3336AC;
constexpr std::uint32_t kRectResults = 0x1D6AC70;
constexpr int kResultStay = 1, kResultRetry = 2, kResultLeave = 4;

std::int32_t f2i(float v) { return core::softFloatToInt32(v); }

}  // namespace

namespace {

// 0x2706E0: the page.
void drawPage(MenuKit& kit) {
  const RaceFacts& racef = kit.state().race;
  kit.infoLine(0x270788, kit.word(word::kTextId));
  kit.picture();
  if (kit.word(word::kState) == kStateConfirm) {
    confirmBox(kit, 0x2708A8);
  } else {
    classBox(kit, 0xE, 0x2707AC);
    // The two lists the game builds on its stack: the ids 0, 1, none, 2 and the labels RETRY, FR MENU, an empty slot and EXIT.
    const std::array<std::int32_t, 4> ids = {0, 1, -1, 2};
    const std::array<std::uint32_t, 4> texts = {stackCopyOfExeText(kLabels), stackCopyOfExeText(kLabels + kLabelStride), stackCopyOfExeText(kLabels + 2 * kLabelStride), stackCopyOfExeText(kLabels + 3 * kLabelStride)};
    choiceList(kit, ids, texts);
    const std::int32_t figure = f2i(static_cast<float>(static_cast<std::int32_t>(racef.playerFigure)) * kit.exeReal(kFigureScale));
    const std::uint32_t text = u1b::bufferText(kit.context().frame, kFigureText, {u1b::FormatArg::number(figure / 1000), u1b::FormatArg::number((figure % 1000) / 10)});
    const int width = kit.textWidth(0x270824, 0x13, text);
    kit.text(0x270858, 0x13, 400 - width / 2, 200, text, kit.colour(0x270840, 0xFB));
    race::send(kit, 0x270878, race::kSendPacket0 + 4 * 3);
    resultsBackdrop(kit, static_cast<std::int32_t>(racef.course));
  }
  if (racef.padsHeld == 1) kit.fill(0x2708F4, kRectResults, 0, 0, 0x280, 0x1C0, 0x80000000u, 0xFFFFFF, 0);
}

// The history entry and the award the choice pushes (`0x28B990(3, class, 0, figure * 0x26D / 100000)`, `0x251240(0x15, course + 7 direction, low byte of the scaled figure)`).
void pushRun(MenuKit& kit) {
  const RaceFacts& racef = kit.state().race;
  career::Record& record = kit.record();
  const std::uint32_t classWord = runner::prefixWord(kit, 0x1E2D14C);
  const std::uint32_t detail = static_cast<std::uint32_t>(static_cast<std::int32_t>(racef.playerFigure) * 0x26D / 100000);
  race::helper(kit, 0x270AA8, 0x28B990, {3, classWord, 0, detail});
  career::HistoryPush push;
  push.mode_kind = 3;
  push.mode_code = static_cast<std::uint8_t>(classWord);
  push.result = 0;
  push.detail = detail;
  push.car = static_cast<std::uint8_t>(kit.exeHalf(kHistoryCars + static_cast<std::uint32_t>(static_cast<std::int32_t>(record.selected_car)) * 12));
  push.course = static_cast<std::uint8_t>(racef.course);
  push.direction = static_cast<std::uint8_t>(racef.direction);
  push.time_word = career::history_time_word(kit.state().outside[outside_word::kRaceMode], racef.modeSub, 0, racef.raceTime);
  career::push_history(record, push);
  const std::int32_t scaled = f2i(static_cast<float>(static_cast<std::int32_t>(racef.playerFigure)) * kit.exeReal(kHistoryScale));
  const std::int32_t low = scaled % 256;   // the game's signed remainder
  const std::int32_t where = static_cast<std::int32_t>(racef.course + racef.direction * 7);
  race::helper(kit, 0x270AF8, 0x251240, {0x15, static_cast<std::uint32_t>(where), static_cast<std::uint32_t>(low)});
  career::raise_award(record, 0x15, where, low, 0);
}

}  // namespace

MenuResult stepResultsFreeRun(MenuKit& kit, std::size_t row) {
  (void)row;
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& selH = kit.word(word::kSelH);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& textId = kit.word(word::kTextId);
  int result = kResultStay;

  if (state == kStateFade) {   // the fade out into the page: no drawing of its own
    textId = 0x1D;
    if (kit.fadeOutStep(0x270980)) state += 1;
    return MenuResult{};
  }
  if (state == kStateChoice) {
    if (sub == 0) {
      const int fade = kit.fadeInStep(0x2709AC);
      if (fade == 1) {
        sub = 1;
      } else if (fade == 2) {
        selV = 2;
        selH = 0;
      }
    }
    if (0x5A < static_cast<std::int32_t>(counter)) textId = selV + 0x20;
    if (sub == 1 && kit.listNav(0x270A18, 3, 0, 0, 0)) {
      counter = 0;
      textId = selV + 0x20;
    }
    if (sub == 2 || (sub == 1 && kit.listConfirm(0x270A50, 0) != 0)) {
      if (!kit.fadeOutStep(0x270A60)) {
        sub = 2;
      } else {
        pushRun(kit);
        if (selV == 0) {
          state = kStateFade;
          result = kResultRetry;
        } else {
          state = kStateConfirm;
          if (selV == 1) {
            kit.word(blockIndex(0x1E30870)) = selV;
            state = kStateLeave;
            result = kResultLeave;
          }
        }
        sub = 0;
      }
    }
  } else if (state == kStateConfirm) {
    if (sub == 0) {
      const int fade = kit.fadeInStep(0x270B64);
      if (fade == 1) {
        sub = 1;
      } else if (fade == 2) {
        selV = 0;
        textId = 0x25;
        counter = 0;
      }
    }
    if (sub == 1) {
      const bool moved = kit.listNav(0x270BBC, 2, 0, 0, 0);
      if (moved || counter == 0x78) {
        if (moved) counter = 0;
        textId = selV + 0x26;
      }
    }
    if (sub == 2 || (sub == 1 && kit.listConfirm(0x270C0C, 0) != 0)) {
      if (!kit.fadeOutStep(0x270C1C)) {
        sub = 2;
      } else {
        kit.word(blockIndex(0x1E30870)) = selV == 0 ? 2 : 0;
        state = kStateLeave;
        result = kResultLeave;
        selV = 0;
        sub = 0;
      }
    }
  } else {
    return MenuResult{};   // any other state: the original returns without drawing
  }
  drawPage(kit);
  MenuResult out;
  out.kind = result == kResultStay ? MenuResultKind::Stay : MenuResultKind::Exit;
  out.code = static_cast<std::uint32_t>(result);
  return out;
}

}  // namespace kamata::ui::menu
