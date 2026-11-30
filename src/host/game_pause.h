#pragma once
// The game's own pause menu in the race (K8 H3, docs/status/k8/h3.md): the screen `pause_game` (`0x25CCC0`, ported in U2a, proved by walk W8) stepped by the race's screen once a tick while the race is paused. It owns what the menus' set-up gives a screen in the front end: a `MenuState` (the screen's pool, the colour table, the words the game keeps outside the menu block), a
// call frame, the services and a pad driver for the menus' words (repeat and decision), and borrows the menus' tables, the record and a layer conversion of its own (the menus' keeps anchor memory per tick).
//
// The race's screen tells it the tick's controls every tick (`feedPads`: the game's pad driver runs before the handler whether or not the race is paused, so the repeat counter is right when a pause opens), when
// a pause opens (`open`) and each paused tick (`step`), and maps the answer to the simulation's pause choice itself: this header includes nothing of the simulation (the layering check).
// Sound: with the menus' sound lent (`Parts::sound`), the pause's cues play through it into a lane the race's sound adds to its block (K8 F1, D1886); the sound page's volumes and output reach that sound
// and the record, not the race's mixer (D1625, D1887). Without it they are counted and not played (docs/status/k8/h3.md 3, D1624).
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "career/record.h"
#include "core/library_random.h"
#include "flow/pad_words.h"
#include "host/control_state.h"
#include "host/menu_services.h"
#include "host/music_word.h"
#include "host/menu_tables.h"
#include "host/race_pause.h"
#include "host/screen_picture.h"
#include "ui/menu/kit/menu_kit.h"
#include "view/menu_calls.h"

namespace kamata::host {

class MenuLayers;
class MenuPadDriver;
class MenuSound;

// The menu block's words a quit leaves (`GamePause::Parts::onQuit`): the block's state and sub mode, and `word::kLeaveTo` (where the runner goes).
struct QuitLeave {
  std::uint32_t state = 0, subMode = 0, leaveTo = 0;
};

class GamePause final : public RacePause {
 public:
  struct Parts {
    const MenuTables& tables;
    MenuLayers& layers;                   // the pause's own conversion (never the menus': it keeps per-tick anchor memory)
    std::vector<std::uint32_t> colours;   // the colour table's words
    career::Record& record;               // the player's record (the sound page's volumes and output)
    MusicWord& music;                     // the game's one music word 0x1DC0040 (music_word.h), the composition root's: the pause opens on it and writes it back when the sound page changes it (the shots and the tests of the pause alone own one)
    bool quiet = false;                   // no line on standard error (the tests)
    MenuSound* sound = nullptr;           // K8 F1: the menus' sound, which plays the pause's cues into `soundLane` while a race runs (null: the calls are counted and not played)
    // Playtest 3: the game has one menu block; the pause steps its own copy. When the pause quits the race (code 4, its only way out to the menus), the words the mode's results it ran left there are handed
    // over (`QuitLeave`) for the menus' block, so that the runner takes the leave the results chose; resume (0) and retire (2) hand nothing. Null: none (the tests of the pause alone).
    std::function<void(const QuitLeave&)> onQuit;
  };
  explicit GamePause(Parts parts);
  ~GamePause() override;
  GamePause(const GamePause&) = delete;
  GamePause& operator=(const GamePause&) = delete;

  // A race begins: the screen's words are as a game's start leaves them (the Grand Prix's chances at their start value: D1626). The music choice is not one of them: `open` reads it from the game's word.
  void reset() override;
  void feedPads(const std::optional<ControlState>& controls, bool paused) override;
  // A pause begins: the state words start over, the persistent ones (the ring's place, the saved bytes, the scroll) stay; the music choice is the game's word as it stands (`Parts::music`).
  void open() override;
  Answer step(const Facts& facts) override;

  // The last step's picture, over the race; null before the first step of a pause.
  const MenuScenePicture* picture() const override { return stepped_ ? &picture_ : nullptr; }
  const view::MenuCallFrame& frame() const { return frame_; }
  // The pool's words, by `ui::menu::pause_game::PoolWord` (the tests compare them with the walk's).
  std::uint32_t poolWord(std::size_t word) const;
  // A test's seam: the walk's trace holds the pause's persistent words and the Grand Prix's chances as the game had them at the pause's first tick (they are not made by any code of the pause).
  void setPoolWord(std::size_t word, std::uint32_t value);
  void setChances(std::uint32_t value);
  const HostMenuServices& services() const { return services_; }

  // K8 F1 (D1886): the pause's sound. A race begins (`startSound`: the menus' sound starts over and renders into the lane) and ends (`stopSound`: it stops and has the ring again); every race tick, paused or not, is
  // bracketed by `beginSoundTick` (before `step`) and `endSoundTick` (after it, before the race's own tick, whose sound adds the lane: `RaceSound::mixIn(soundLane())`), so a cue's tail plays out after the
  // pause closes. The menus' sound has its own state and draws from this screen's own generator, never the race's: nothing of it reaches the simulation. No-ops without `Parts::sound`.
  void startSound() override;
  void stopSound() override;
  void beginSoundTick() override;
  void endSoundTick() override;
  std::vector<std::int16_t>* soundLane() override { return parts_.sound != nullptr ? &lane_ : nullptr; }
  std::uint64_t ticks() const { return ticks_; }

 private:
  Parts parts_;
  std::unique_ptr<ui::menu::MenuState> state_;
  std::unique_ptr<MenuPadDriver> pads_;
  std::array<flow::PadWords, 2> words_{};
  view::MenuCallFrame frame_;
  ui::menu::CallRecorder calls_;
  HostMenuServices services_;
  core::LibraryRandomStream random_{0};
  MenuScenePicture picture_;
  std::size_t row_ = 0;
  std::uint64_t ticks_ = 0;
  bool stepped_ = false;
  bool codeNoted_ = false;
  std::vector<std::int16_t> lane_;
  bool soundOn_ = false;
};

}  // namespace kamata::host
