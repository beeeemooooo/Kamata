#pragma once
// What the menus ask of the program (K8 H0, K3 contract `ui::menu::MenuServices`, docs/status/k8/k3.md): the game's sound calls, the library's random draws and the loader's polls, made at the point of the original's call.
//
//  - Random: one draw of the flow's shared library stream (`flow::ScreenContext::random`), so the next screen continues from the state the menus leave. The stream is lent for a tick (`bind`). The bank set's reseed
//    that the game makes in some screens arrives as a sound call with its own arguments and is not made here (register row D1392).
//  - Sound: with a `MenuSound` (`useSound`, K8 A1: every `--menus` run) each call is made on it and the queries are answered from its state. With none (the tests of the wiring) no cue is played: a call is counted, and logged once for each kind of call (each function and, for a cue, each cue number) so the log names what a run
//    asked for and never floods. The music's current track is kept so that the screens that ask "is it track N already" are answered as the game would (MusicStart sets it, the stops clear it to -1).
//    Nothing is fatal. What the host can already play (the opening cinematic's stream) is the flow's music (`FlowMusic`), reached through its own cues, not through this.
//  - Loader: every poll answers "done" at once (the game's waits become zero-length here: the real loads are the host's and are instant or already done, register row D1391). A `ResourceLoad` poll is also
//    recorded as the screen's list of loaded picture files (the later load into a heap replaces the earlier one, but for the load under the VS menu's heap mark, `useHeapMark`), which decides which picture a sprite with several sources shows (the layer builder's art).
#include <cstdint>
#include <functional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "assets/release.h"
#include "core/library_random.h"
#include "host/menu_car_gate.h"
#include "ui/menu/kit/menu_services.h"

namespace kamata::host {

class MenuSound;   // host/menu_sound.h

// Where a line of the log goes (the program's standard error; a test collects them).
using MenuLogLine = std::string;

class HostMenuServices final : public ui::menu::MenuServices {
 public:
  // The stream to draw from for the tick being stepped; null outside a tick (a draw then returns 0 and is counted).
  void bind(core::LibraryRandomStream* random) { random_ = random; }

  // The menus' sound (K8 A1): with one, the sound calls are made on it (the game's functions over the race's sound state and mixer) and the queries are answered from its state; with none the calls are counted and logged
  // as the header's text says. Not owned; it outlives the services.
  void useSound(MenuSound* sound) { target_ = sound; }

  // K8 G2: the garage's car loads wait for the scene's car set (`MenuCarGate`); none: they are answered at once. Not owned; it outlives the services.
  void useCarGate(const MenuCarGate* gate) { carGate_ = gate; }

  // D2009: the VS menu's heap mark (`assets::MenuRelease::vsHeapMark`): while its load is in memory, the load that goes above the mark leaves it there; without this call every load into a heap replaces what it held.
  void useHeapMark(const assets::MenuRelease::HeapMarkLoad& mark) { heapMark_ = mark; }

  // The race loader the music player's hand-off polls (`LoaderFn::RaceLoad`, `0x217678`): the host's answer (0 busy, 1 done), asked once a poll; none: done at once. Held by value; whatever it captures must outlive the services.
  using RaceLoadPoll = std::function<std::int32_t()>;
  void useRaceLoad(RaceLoadPoll poll) { raceLoad_ = std::move(poll); }

  std::int32_t sound(ui::menu::Site site, ui::menu::SoundFn fn, std::span<const std::int32_t> args) override;
  std::uint32_t random(ui::menu::Site site) override;
  std::int32_t loader(ui::menu::Site site, ui::menu::LoaderFn fn, std::span<const std::int32_t> args) override;

  // The counts since the start (or `clearCounts`): every call is counted, none is played.
  std::uint64_t sounds() const { return sounds_; }
  std::uint64_t draws() const { return draws_; }
  std::uint64_t loads() const { return loads_; }
  // The same for one tick: the browser's overlay.
  std::uint64_t soundsThisTick() const { return soundsTick_; }
  void startTick() { soundsTick_ = 0; }

  // The menus' loader after the ending (`LoaderFn::MenusLoad`): the ending's entry 900 overwrote the menus' heap, so the loader the runner polls each tick answers busy until its `polls`th poll, which answers done
  // (the original's reload took 93 ticks). The real loads are the host's and already done, so this is the original's pace only; without a reload the loader answers done at once.
  void reloadMenus(std::uint32_t polls) { menusBusy_ = polls > 0 ? polls - 1 : 0; }
  // After the ending: the original's 93 polls, ticks 20411 to 20503 of run k8-end-c [observed]. DECISION (K8 ending): this reproduces the original's timing so that the status report opens on its tick; it is not a
  // real load (the host's loads are done), and no host work waits on it.
  static constexpr std::uint32_t kEndingReloadPolls = 93;
  void reloadMenusAfterEnding() { reloadMenus(kEndingReloadPolls); }
  // The picture files the screen has loaded, the later last: the entries of each `ResourceLoad(first, count, heap)` that is still in memory.
  const std::vector<std::uint32_t>& loadedEntries() const { return loaded_; }
  // Incremented whenever `loadedEntries` changes, so that the art made from it is made again only then.
  std::uint64_t loadedVersion() const { return loadedVersion_; }
  void forgetLoaded();

  // Each line the log wrote (to stderr and kept for the tests).
  const std::vector<MenuLogLine>& log() const { return log_; }
  void quiet(bool on) { quiet_ = on; }

  // The track the music is on (-1 none), as the screens ask.
  std::int32_t track() const { return track_; }

 private:
  void note(const std::string& line);
  std::int32_t soundOn(MenuSound& target, ui::menu::Site site, std::uint32_t function, std::span<const std::int32_t> args);

  MenuSound* target_ = nullptr;
  const MenuCarGate* carGate_ = nullptr;
  RaceLoadPoll raceLoad_;
  std::uint32_t menusBusy_ = 0;   // the busy answers `LoaderFn::MenusLoad` still gives (`reloadMenus`)
  bool failureNoted_ = false;
  core::LibraryRandomStream* random_ = nullptr;
  std::uint64_t sounds_ = 0, soundsTick_ = 0, draws_ = 0, loads_ = 0;
  std::int32_t track_ = -1;
  std::set<std::pair<std::uint32_t, std::int32_t>> seen_;   // (function, cue number) logged
  struct Heap {
    std::uint32_t heap, first, count;
  };
  std::vector<Heap> heaps_;
  assets::MenuRelease::HeapMarkLoad heapMark_{};
  std::vector<std::uint32_t> loaded_;
  std::uint64_t loadedVersion_ = 0;
  std::vector<MenuLogLine> log_;
  bool quiet_ = false;
};

}  // namespace kamata::host
