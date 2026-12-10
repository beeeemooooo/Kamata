#include "host/game_pause.h"

#include <algorithm>
#include <cstdio>

#include "host/menu_layers.h"
#include "host/menu_pad_driver.h"
#include "host/menu_pad_words.h"
#include "host/menu_sound.h"
#include "ui/menu/machine/menu_machine.h"
#include "ui/menu/machine/menu_screen.h"
#include "ui/menu/screens/pause_game/pause_game.h"

namespace kamata::host {

namespace {

namespace pg = ui::menu::pause_game;
namespace out = ui::menu::outside_word;

constexpr std::uint32_t kResume = 0, kRetire = 2, kQuit = 4, kSoundPage = 16;   // (the screen's result while it is up: `state + 6`, 16 on the sound page)
// The Grand Prix's chances left (0x1E2D140): a signed halfword, the word below the record's slot. Its start value is the stock pause's "Chance 3" (the first pause of walk W8's race): D1626.
constexpr std::size_t kChancesWord = out::kRecordPrefix + (0x1E2D140 - 0x1E2D100) / 4;
constexpr std::uint32_t kChancesAtStart = 3;
constexpr std::uint32_t kLettersHandle = 1;   // the 3D letters' model is the builder's art (D1542): any non-zero handle
// The flow's handler word (`0x334E04`) while a race runs: 0x20001 (`0x212748`, the handler table `0x2F2A68`). The pause and the results it runs in place are race-side handlers: the kit records their sends (the information
// line's glyph sheet, the hint strip's picture) only off the menus' handler (`MenuKit::raceSide`). Left at 0, a Free Run's or a retire's page drew its information line from the course backdrop's upload (Kamata#20).
constexpr std::uint32_t kRaceHandler = 0x20001;
constexpr std::uint32_t kLayerScreen = kLayerKeyPause;

}  // namespace

GamePause::GamePause(Parts parts) : parts_(std::move(parts)), state_(std::make_unique<ui::menu::MenuState>()), pads_(std::make_unique<MenuPadDriver>()) {
  services_.quiet(parts_.quiet);
  const int row = ui::menu::findScreenByName("pause_game");
  row_ = row < 0 ? 0 : static_cast<std::size_t>(row);
  picture_.frame = &frame_;
  picture_.layers = &parts_.layers;
  picture_.overlay = true;
  reset();
}

GamePause::~GamePause() { stopSound(); }

void GamePause::startSound() {
  if (parts_.sound == nullptr) return;
  lane_.clear();
  parts_.sound->restart();   // the menus' sound was stopped when the race began; nothing of the menus plays on
  parts_.sound->renderInto(&lane_);
  services_.useSound(parts_.sound);
  soundOn_ = true;
}

void GamePause::stopSound() {
  if (!soundOn_) return;
  soundOn_ = false;
  services_.useSound(nullptr);
  parts_.sound->stopAll();
  parts_.sound->renderInto(nullptr);
  lane_.clear();
}

void GamePause::beginSoundTick() {
  if (!soundOn_) return;
  parts_.sound->bind(&random_);   // this screen's own generator (no menu bank draws from it), never the race's
  parts_.sound->beginTick();
}

void GamePause::endSoundTick() {
  if (!soundOn_) return;
  parts_.sound->endTick();
  parts_.sound->bind(nullptr);
}

void GamePause::reset() {
  *state_ = ui::menu::makeMenuStart();
  const std::size_t n = std::min(parts_.colours.size(), state_->kit.colours.size());
  for (std::size_t i = 0; i < n; ++i) state_->kit.colours[i] = parts_.colours[i];
  state_->outside[kChancesWord] = kChancesAtStart;
  services_.forgetLoaded();
  stepped_ = false;
}

void GamePause::feedPads(const std::optional<ControlState>& controls, bool paused) {
  std::optional<ControlState> fed = controls;
  if (fed && paused) fed->back = fed->back || fed->escape;   // the menu's Triangle; the race's Escape is the Start that pauses
  words_ = pads_->step(fed, /*withSquare=*/true);
}

void GamePause::open() {
  std::array<std::uint32_t, ui::menu::kScreenPoolWords>& pool = state_->screen[row_];
  pool[pg::kCursor] = pool[pg::kCounter] = pool[pg::kState] = pool[pg::kTimer] = pool[pg::kEditing] = 0;
  pool[pg::kMusicChoice] = static_cast<std::uint32_t>(parts_.music.get());   // the game's word as it stands (the card's choice, or the last sound page's), -1 none
  // The menu block as the race's start leaves it (the game's one block: the runner's race states and `0x250440` write state 0xB, sub 0): the mode's results that the retire runs in place begin there (playtest 3: the
  // Free Run's stood at state 0, which none of its states is, and the pause never ended).
  state_->block[ui::menu::word::kState] = ui::menu::word::kRaceStartState;
  state_->block[ui::menu::word::kSubMode] = 0;
  stepped_ = false;
}

GamePause::Answer GamePause::step(const Facts& facts) {
  ui::menu::MenuState& state = *state_;
  state.outside[out::kFlowHandler] = kRaceHandler;
  state.outside[pg::kOutsideMode] = facts.raceMode;
  state.outside[pg::kOutsidePort] = facts.port;
  state.outside[pg::kOutsideTouch] = 0;
  state.outside[pg::kOutsideLetters] = kLettersHandle;
  state.race = facts.race;

  ui::menu::MenuPads pads;
  for (std::size_t port = 0; port < 2; ++port) pads.pad[port] = menuPadOf(words_[port]);
  frame_.clear();
  calls_.reset();
  services_.bind(&random_);
  services_.startTick();
  parts_.tables.bindPool(&frame_.textPool);
  ui::menu::MenuContext context{frame_, services_, parts_.tables.kit(), calls_, parts_.record, nullptr, nullptr};
  ui::menu::MenuKit kit(state, pads, context);
  const ui::menu::MenuResult result = ui::menu::screenRegistry()[row_].step(kit, row_);
  parts_.tables.bindPool(nullptr);
  services_.bind(nullptr);
  parts_.layers.observe(frame_, kLayerScreen);
  ++ticks_;
  stepped_ = true;
  // The menu's music word is the game's one word 0x1DC0040 (music_word.h): a track chosen on the sound page is the word the race's loads hold, for a Retry's set-up and the resume.
  parts_.music.set(static_cast<std::int32_t>(state.screen[row_][pg::kMusicChoice]));

  switch (result.kind) {
    case ui::menu::MenuResultKind::Stay:
      if (result.code == kSoundPage) return {Kind::SoundPage, result.code};   // the sound page (the handler's case 16: the race answers it)
      return {};
    case ui::menu::MenuResultKind::Unported: return {Kind::Unported, 0};
    case ui::menu::MenuResultKind::RaceStart: break;
    case ui::menu::MenuResultKind::Exit:
      if (result.code == kQuit && parts_.onQuit) parts_.onQuit(QuitLeave{state.block[ui::menu::word::kState], state.block[ui::menu::word::kSubMode], state.block[ui::menu::word::kLeaveTo]});
      if (result.code == kResume) {   // the resume carries the menu's music word (the simulation copies it into the race's track when the sound page was shown)
        Answer resume{Kind::Exit, result.code};
        resume.musicChoice = static_cast<std::int32_t>(state.screen[row_][pg::kMusicChoice]);
        return resume;
      }
      if (result.code == kRetire || result.code == kQuit) return {Kind::Exit, result.code};
      break;
  }
  if (!codeNoted_ && !parts_.quiet) std::fprintf(stderr, "pause: the screen ended with a result the race does not know (%u); the pause goes on\n", static_cast<unsigned>(result.code));
  codeNoted_ = true;
  return {};
}

std::uint32_t GamePause::poolWord(std::size_t word) const { return state_->screen[row_][word]; }

void GamePause::setPoolWord(std::size_t word, std::uint32_t value) { state_->screen[row_][word] = value; }

void GamePause::setChances(std::uint32_t value) { state_->outside[kChancesWord] = value; }

}  // namespace kamata::host
