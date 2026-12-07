#pragma once
// The game's menus as the one screen of the flow's `Mode::Menus` (K8 H0, docs/status/k8/u0c2.md 3, docs/K8_PLAN.md 3.1 and 3.3 decision 9). Behind `flow::Screen` it steps the menu machine (`ui::menu::stepMenu`) once
// a tick: the pad words the lead-in handed in `ScreenInput::pads` become the kit's `MenuPads`, the machine runs over the one `MenuState`, the host's `MenuServices` and `career::Record`, and the machine's result is the
// flow's exit. It owns the `MenuState` and keeps it across a race (u0d.md section 2): a menus entry from a race, the ending or a failed load goes on where the menus were; an entry from the title starts them again.
//
// What a result means here:
//   Stay        the menus go on.
//   RaceStart   the Grand Prix runner's typed choice: the race `raceStartOfMenus` makes of it (menu_race_start.h) is loaded and the exit is `RaceChosen`; a run with no races to load logs it and keeps it (`chosenRace`) and goes on.
//               A choice no race can have is logged once and the menus stay (the runner keeps answering RaceStart). On the first tick after a race the runner's stale RaceStart is discarded and the menus start at the main menu (D1425).
//               This relies on the flow's wait (Mode::Loading) stepping at least once between the menus and the race, so that the return is a gap in `context.tick`.
//   Exit        `ui::menu::MenuExit`: `kMenuExitBack` the title, `kMenuExitEnding` the ending; `kMenuExitMusicPlayer` the music player when its preview was loaded
//               (`MusicPlayer`), else logged once and the menus go on into the options' loading state; another code is logged once and the menus go on.
//   Unported    a screen no one has ported yet: the log names it once, a line of the overlay says so while it is shown, and the menus return to the main menu (the run never fails for a missing screen). In a browser
//               run the screen stays, the line says it is not ported.
//
// The picture is the tick's calls (`view::MenuCallFrame`) and the layer builder's conversion (`MenuLayers`). The pad words come in `flow::PadWords`; the race choice's types (`menu_race_start.h`) bring the simulation's start words in through `race_start.h`.
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>

#include "career/record.h"
#include "core/live_pad_setups.h"
#include "flow/screen.h"
#include "host/demo_source.h"
#include "host/menu_browser.h"
#include "host/menu_layers.h"
#include "host/menu_race_start.h"
#include "host/menu_services.h"
#include "host/menu_tables.h"
#include "host/menu_text_bank.h"
#include "host/music_player_preview.h"
#include "host/race_controls.h"
#include "host/race_loads.h"
#include "host/screen_picture.h"
#include "host/sound_assets.h"
#include "host/turntable_frames.h"
#include "ui/loading/loading_constants.h"
#include "ui/menu/machine/menu_machine.h"
#include "view/loading_frame.h"

namespace kamata::host {

class MenuFlowScreen final : public flow::Screen, public ScreenPictureSource {
 public:
  struct Parts {
    const MenuTables& tables;
    MenuLayers* layers = nullptr;         // the pictures' conversion; null: no picture is made (the tests of the wiring)
    std::vector<std::uint32_t> colours;   // the colour table's words (`assets::MenuColours::words`), the kit's state at the menus' start
    career::Record record{};              // the career the menus show: loaded from `--save`, else a fresh record
    // `record` is a loaded career (`--save`): the menus' first tick (`0x24D668`) rebuilds the record as the game's boot does (difficulty 0, default options, no awards), so the screen puts the career it held
    // before that tick back, byte for byte (this record at the start, the session's on a later first tick), as the game's Load would, and hands its sound levels and output to the menus' sound (`career::applied_options`; K8 F1, D1880, D1881). False: the first tick's record stays.
    bool recordLoaded = false;
    RaceLoads* races = nullptr;           // where a typed race choice is loaded; null: this run has no races
    DemoSource* demos = nullptr;          // told the options' volumes at every step (`DemoSource::useSoundSteps`), so the attract's demos play at them; null: no demos
    const RaceControls* controls = nullptr;   // the browser's keys; null: no browser
    bool browse = false;                  // the screen browser (`--browse`)
    std::string screen;                   // the screen to enter first (`--screen`): a registry name; empty: the main menu; one of the ending's handlers: the ending at once (K8)
    bool quiet = false;                   // no line on standard error (the tests)
    career::SaveStore* store = nullptr;   // the player's saved careers (`MenuContext::store`); null: a screen that saves behaves as if nothing could be saved
    MenuSound* sound = nullptr;           // the menus' sound (K8 A1): ticked once for every step of the screen, restarted with the menus, stopped when they end; null: the sound calls are counted and not played
    const MenuTextBank* textBank = nullptr;   // the information line's bank, followed to the layout block the machine installed; null: the line draws nothing
    bool logStates = false;               // --menus-states: a line on standard error each time the machine's group, screen or state changes (to script a run with --press)
    const TurntableFrames* turntableFrames = nullptr;   // playtest 4: the turntable paths' frame counts; null: the status report keeps the intro's 0x4B0 (said once)
    const ui::LoadingConstants* loading = nullptr;      // the "Now Loading" animation's constants, for a screen that draws it (`view::loading_draw`); null: such a tick shows the menus' layer (it holds nothing else)
    assets::MenuRelease::HeapMarkLoad heapMark{};   // D2009: the VS menu's heap mark (`MenuRelease::vsHeapMark`, `HostMenuServices::useHeapMark`); none: every load into a heap replaces what it held
  };
  explicit MenuFlowScreen(Parts parts);
  ~MenuFlowScreen() override {
    if (parts_.textBank != nullptr) parts_.textBank->follow(nullptr);   // the shared bank must not keep a pointer into this screen's state
    if (parts_.textBank != nullptr) parts_.textBank->useMenus();        // K8 R7: nor be left on a race's text file
  }
  // K8 G2: what the garage's car loads wait for (the scene painter of a run that draws every tick: the window, `--shot-async`); none (the default): they are answered at once. Not owned.
  void useCarGate(const MenuCarGate* gate) { services_.useCarGate(gate); }
  MenuFlowScreen(const MenuFlowScreen&) = delete;   // the picture points at the screen's own frames
  MenuFlowScreen& operator=(const MenuFlowScreen&) = delete;

  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override;
  flow::ScreenExit exit() const override { return exit_; }
  // The tick's picture: the menus' layer, or the loading screen's on a tick whose screen drew the animation `0x245A88` (the music player's hand-off: the game draws nothing else then).
  ScreenPicture picture() const override { return loadingShown_ ? ScreenPicture(&loadingFrame_) : ScreenPicture(&picture_); }

  // What the last tick made: the calls (the test hashes them: `view::hashMenuCallFrame`) and the machine's words.
  const view::MenuCallFrame& frame() const { return frame_; }
  const ui::menu::MenuState& state() const { return *state_; }
  const career::Record& record() const { return record_; }
  career::Record& record() { return record_; }   // the race's pause (`GamePause`) edits the sound page's bytes in the player's record
  const HostMenuServices& services() const { return services_; }
  // The ending's entry 900 overwrote the menus' heap: the loader the Grand Prix runner polls on its leave takes the original's 93 polls to be done (`HostMenuServices::reloadMenusAfterEnding`).
  void reloadMenusAfterEnding() { services_.reloadMenusAfterEnding(); }
  std::uint64_t ticks() const { return ticks_; }
  // The screens the machine could not run (named once each): `Unported` results counted.
  std::uint64_t unported() const { return unportedCount_; }
  // The text of the overlay line the last tick put over the picture (empty: none).
  const std::string& overlay() const { return overlay_; }
  // The race the menus chose when the last tick ended them with `RaceChosen`, whether or not this run has races to load (the shot and the tests read it); empty before.
  const std::optional<RaceStart>& chosenRace() const { return chosenRace_; }
  const std::optional<MenuRaceChoice>& chosenChoice() const { return chosenChoice_; }

  // K8 H4: a race-side screen of the game stepped over the menus' own state, record, services and frame, as the race's results handler `0x212DA8` steps `0x274018` over the one menu block (docs/status/k8/h4.md 2.3).
  // `beginRaceSide` is what the game does before it (`0x250440`: the block's state 0xB, sub 0) and restarts the menus' sound; `stepRaceSide` is one tick of the registry's screen `row` without the dispatcher (the screen
  // brackets itself with its draw states), with the race's words and the outside inputs (race mode, port 0, the letters' handle) written first. The picture is the caller's: `frame()` holds the tick's calls.
  void beginRaceSide();
  void endRaceSide();   // the race-side screen ended: the menus' sound is stopped, as when the menus end (D711)
  // The race's pause quit the race (playtest 3, `GamePause::Parts::onQuit`): the block words the mode's results it ran left (its state and sub mode, `word::kLeaveTo`) become the menus' block's, as the game's one
  // block holds them.
  void takeQuitLeave(std::uint32_t state, std::uint32_t subMode, std::uint32_t leaveTo);
  // The runner's states 6 and 8, which the flow's wait replaces (the chances 3, the block's state 0xB and sub 0): made when the menus' race choice is taken, and by a test that starts a race without the menus' choice.
  void startRaceWords();
  // Playtest 4 (O4): the Grand Prix as the oracle's `pt4-trophy` run had it at its NEXT press (h6's pokes, `0x1E2D17C` = `0x2000100`, `0x1E2D14C` = `0x30000`, the places 0): class 0, round 3 (the last), difficulty 1,
  // progress 0, milestones 2, the chances of a started race. Over a menus' state that has run its first tick; the results' first `stepRaceSide` after it (with a won final round's `RaceFacts`) lists the round.
  void putGrandPrixFinalRound();
  // The record's class half-word `0x1E2D14A` (the Grand Prix's class, and the Duel's: its medal is award model 3 plus it), as the oracle's `rs-duelfifth-a` poked it (4: the fifth opponent's).
  void putRecordClass(std::uint32_t value);
  // The kit's fade counters with no fade under way (entering 0x80, leaving 0), as the oracle's results runs have them at the results' first tick (W42's trace): the menus' first tick has stepped the entering one.
  void putSettledFades();
  // `sound`: `Menus` (the results) brackets the tick with the menus' sound, which writes the output; `None` (K8 RP: the replay's overlay, which makes no sound) leaves it alone, since the race's sound owns the output
  // while the replay plays.
  enum class RaceSideSound : std::uint8_t { Menus, None };
  ui::menu::MenuResult stepRaceSide(std::size_t row, const std::array<flow::PadWords, 2>& pads, std::uint32_t raceMode, const ui::menu::RaceFacts& race, flow::ScreenContext& context,
                                    RaceSideSound sound = RaceSideSound::Menus);
  // K8, the ending: one tick of a handler of the attract list (the registry's `ScreenKind::Ending` rows: the ending's set-up and staff roll) over the menus' own state, record, services and sound, with the
  // flow's handler word `handler` written first (the screen writes the next one when it exits: its result's code). No dispatcher, no prelude; the picture is the caller's (`frame()`).
  ui::menu::MenuResult stepHandler(std::size_t row, const std::array<flow::PadWords, 2>& pads, std::uint32_t handler, flow::ScreenContext& context);
  // K8 RP: what a race-side screen's own start writes in the menus' state outside its tick (`start`, the screen's function: the replay's start `0x216408` sets the overlay's counter, `0x25F868`).
  void startRaceSide(std::size_t row, void (*start)(ui::menu::MenuState& state, std::size_t row)) { start(*state_, row); }
  // The music player (docs/status/k8/music-player.md): its preview is loaded behind screen 0B's race-loader poll (`MusicPlayerPreview`, with `Parts::demos`; none: the hand-off is logged and the menus go on), and
  // the menus' exit `MusicPlayer` hands off to the flow's player. `endMusicPlayer` is the player's end, made at the menus' entry from it: the preview goes, and the options' loader takes the original's 93 polls (as
  // after the ending).
  void endMusicPlayer();
  // One tick of the player's row (`music_room`) under the preview's handler word, bracketed by the menus' sound; `soundEnd`: the demo wrapper's music stop at its fade's count 10 comes first in the tick.
  ui::menu::MenuResult stepMusicRoom(std::size_t row, const std::array<flow::PadWords, 2>& pads, bool soundEnd, flow::ScreenContext& context);
  static constexpr std::uint32_t kMusicPlayerHandler = 0x20005;   // the demo handler in its preview mode
  // The menus' sound, for the music player's screen (the demo wrapper's own calls at the fade's count 10); null: none.
  MenuSound* sound() const { return parts_.sound; }

 private:
  std::int32_t pollPreview();   // the race loader's answer to the hand-off (`HostMenuServices::useRaceLoad`)
  // One tick of a registry row outside the dispatcher, shared by `stepRaceSide` and `stepHandler`: `words` writes the caller's own inputs after the menus' (menu_flow_screen.cpp).
  ui::menu::MenuResult runScreenTick(std::size_t row, const std::array<flow::PadWords, 2>& pads, flow::ScreenContext& context, MenuSound* sound, const std::function<void()>& words);
  void reset();   // the menus start again: a fresh machine state over the colour table
  void putLoadedRecord(const career::Record& held);   // `Parts::recordLoaded`: the career held before the first tick back over its rebuild, its options to the sound
  void enterBrowsed(int row);
  flow::ScreenStatus finish(const ui::menu::MenuResult& result);
  void makeOverlay();
  void showLoading();   // the tick's loading draw, if its screen made one, as `loadingFrame_`
  void writeInputs();
  std::uint32_t turntableFrames();   // playtest 4: the status report's turntable count (`writeInputs`)
  void refuseRace(const std::string& why);   // a chosen race the host cannot make: the overlay's line, the log once, the main menu
  void note(const std::string& line);

  Parts parts_;
  std::unique_ptr<ui::menu::MenuState> state_;
  career::Record record_;
  view::MenuCallFrame frame_;
  view::MenuCallFrame shown_;   // the frame with the overlay's text, while there is an overlay
  ui::menu::CallRecorder calls_;
  HostMenuServices services_;
  std::optional<MenuBrowser> browser_;
  MenuScenePicture picture_;
  view::LoadingFrame loadingFrame_;
  bool loadingShown_ = false;
  flow::ScreenExit exit_ = flow::ScreenExit::Next;
  std::uint64_t ticks_ = 0;
  std::uint64_t unportedCount_ = 0;
  bool started_ = false;
  bool endingFirst_ = false;   // `--screen` named one of the ending's handlers: the first step leaves for the ending
  bool firstScreenEntered_ = false;
  std::string overlay_;
  std::string unportedName_;
  std::uint32_t unportedTicks_ = 0;   // how many more ticks the "not ported" line stays
  std::set<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>> unportedSeen_;
  std::set<std::uint32_t> exitCodesSeen_;
  std::set<std::string> refusedRaces_;   // the causes of refused races already logged
  bool raceNoteDone_ = false;
  bool turntableMissNoted_ = false;   // playtest 4: a missing turntable count is said once
  bool quiet_ = false;
  core::LivePadSetups livePads_{};   // `MenuContext::livePadConfig`
  std::optional<MusicPlayerPreview> preview_;   // the music player's preview load (with `Parts::demos`)
  std::uint32_t previewGroup_ = kBootCourseGroup;   // the hub's course group (`0x1DBFCF8`): the boot's 2, then the last race's
  static constexpr std::uint32_t kBootCourseGroup = 2;
  bool previewNoted_ = false;   // a preview that cannot be had is said once
  std::optional<RaceStart> chosenRace_;
  std::optional<MenuRaceChoice> chosenChoice_;
  std::array<std::uint32_t, 6> lastLogged_{0xFFFFFFFFu, 0, 0, 0, 0, 0};   // group, screen, state, sub mode and the two selection words at the last `--menus-states` line
  std::uint64_t lastTick_ = 0;  // the flow's tick of the last step: an entry is a step that does not follow it
  bool afterRace_ = false;   // the menus were just entered from a race: a `RaceStart` result of the first tick is the finished race's, not a new choice
};

}  // namespace kamata::host
