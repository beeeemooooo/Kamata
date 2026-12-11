#pragma once
// The sound of the game's menus (K8 A1, docs/status/k8/a1.md): the game's sound functions the menus call (`0x2A0440`, `0x2A0A50`, the music's `0x2A1118` and its neighbours, the voice pair, the ramps) over the race's sound
// state and mixer, not beside them. It owns a `sim::SoundState` and the menus' `sim::SoundData` (the groups of the menu banks, `load::loadMenuSoundData`), the port's functions run over them (`startSound`, `startMusicStream`, ...),
// and a `RaceSound` (adapter and mixer) renders each tick's block into the run's ring. Nothing here knows the menus' screens or `ui`: `HostMenuServices` maps `ui::menu::SoundFn` to the named functions below.
//
// Determinism: the state changes only in these functions and in the tick, a pure function of the calls and of the mixer's report of the block before, in tick order, with no clock. The order inside a tick is the race's:
// `beginTick` (the streams' callbacks from the report, then the flush of the voices the calls of the tick before left), the menu's calls (events they make wait), `endTick` (the block is rendered from all of them).
// A call of tick N is heard in the block of tick N + 1 for the voices (the flush), and in the block of tick N for a stream's start. A library draw (a pitch spread: none of the menu banks has one) comes from the stream lent for the tick (`bind`).
//
// Faults: the port refuses what the game would never do (`sim::SimFault`). The menus never fail for sound: the first refusal is kept (`failure`), the mixer is silenced and every later call does nothing.
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/sound/dj_package.h"
#include "core/library_random.h"
#include "core/outcome.h"
#include "host/audio_ring.h"
#include "host/race_sound.h"
#include "host/screen_sound.h"
#include "host/sound_assets.h"
#include "host/sound_wants.h"
#include "host/tail_worker.h"
#include "load/sound_load.h"
#include "sim/events.h"
#include "sim/sim_data.h"
#include "sim/sound_state.h"

namespace kamata::host {

// What the menus' mixer plays from in memory: the decoded menu banks and the team voice banks. The music the screens start (the tracks 2 to 5, the Grand Prix standings' 0x15 and 0x16, the ending's 0x17: archive
// entry `id - 1`, docs/behaviour/streams.md 4) is read from the disc as it plays, whichever it is.
SoundWants menuSoundWants();

class MenuSound;

// The menus' sound made from the user's game: the tables of the menu banks, the groups of every team's voice bank, and the banks decoded (`menuSoundWants`), with the music streaming from the disc. Made with the
// menus' other data, before the first tick. Fails, saying which step and why.
core::Outcome<std::unique_ptr<MenuSound>> makeMenuSound(assets::GameFiles& game, const assets::ExecutableImage& image);

// The same, from the disc at `disc` (a game and its executable opened for this alone, then closed): the windowed run makes it at the start, apart from the menus' pictures, so that the logo and the title
// are heard before the menus are loaded (fast boot, docs/status/k8/fast-boot.md).
core::Outcome<std::unique_ptr<MenuSound>> makeMenuSound(const std::filesystem::path& disc);

// It is also the attract screens' sound (`ScreenSound`, playtest 1.3): the logo and the title render on it while they are in front.
class MenuSound final : public ScreenSound {
 public:
  // `data` from `load::loadMenuSoundData`, `voiceBanks` from `load::loadBankGroups` for every bank the loader brings in while a screen runs (by archive entry), `assets` from `loadSoundAssets(menuSoundWants())`.
  MenuSound(sim::SoundData data, std::map<std::uint32_t, std::vector<load::BankGroup>> voiceBanks, SoundAssets assets);
  MenuSound(const MenuSound&) = delete;
  MenuSound& operator=(const MenuSound&) = delete;

  // The run's one ring (as `RaceSound::borrowOutput`); the menus' blocks go to it when it is lent.
  void borrowOutput(AudioRing& ring) {
    finishBlock();
    mixer_.borrowOutput(ring);
  }
  void dropOutput() {
    finishBlock();   // (a destructor calls this: a block that failed is kept as the failure, not thrown)
    mixer_.dropOutput();
    lentRing_ = nullptr;   // a lane ending later must not give back a ring that was taken away (the window closed mid-race)
  }
  // K8 F1 (D1886): the blocks go to `lane` instead of the ring (the race's pause: the race's sound adds the lane to its own block, `RaceSound::mixIn`, so one block a tick reaches the ring); nullptr gives the ring
  // back. While a lane is set the capture (`captureInto`) is the lane.
  void renderInto(std::vector<std::int16_t>* lane);

  // The menus start (again): a state as the sound's set-up leaves it, nothing playing.
  void restart() override;
  // The menus end for a race: everything stops now (the race builds its own sound state, D711).
  void stopAll();

  // Appends every block rendered from now on to `out` (interleaved stereo, as `RaceSound::captureInto`): a test's way to hear what the menus made. `out` must outlive the run; nullptr stops it.
  void captureInto(std::vector<std::int16_t>* out) {
    finishBlock();
    mixer_.captureInto(out);
  }

  // The stream the voice starts draw from for the tick being stepped; null outside a tick.
  void bind(core::LibraryRandomStream* random) { random_ = random; }

  // The tick (see the header's order). `beginTick` before the menu's calls, `endTick` after: exactly one block is rendered.
  void beginTick() override;
  void endTick() override;

  // The game's functions. Each is a no-op after a failure.
  void cue(std::int32_t sound, std::int32_t volume, std::int32_t ramp) override;   // 0x2A0440
  bool soundStart(std::int32_t id, std::int32_t volume, std::int32_t ramp);      // 0x2A0A50: a voice, or a DJ clip on the clip channel (`bindDjClips`); false for an id that takes the queue (no menu makes one)
  std::int32_t playing();                                                        // 0x2A0818
  void stopGameSound();                                                          // 0x2A0898
  void clearRequests();                                                          // 0x2A06B8: the request slots and the queue emptied, the game's handle stopped (the music player's hand-off)
  void startPair(std::int32_t first, std::int32_t second, std::int32_t volume, std::int32_t secondVolume, std::int32_t ramp) override;   // 0x2A0460
  std::int32_t pairHandle();                                                     // what 0x2A0460 returns: the second sound's voice (the word 0x334C50's bits 2 to 7)
  void stopPair() override;                                                      // 0x2A0558
  void fadeRamp(std::int32_t ramp, std::int32_t frames);                         // 0x299418
  void raiseRamp(std::int32_t ramp, std::int32_t frames);                        // 0x299438
  void musicStart(std::int32_t id, bool paused);                                 // 0x2A1118
  std::int32_t musicQuery();                                                     // 0x2A1008
  std::int32_t musicReady();                                                     // 0x2A1340 (0x298180)
  void musicGo();                                                                // 0x2A1360
  void musicStop();                                                              // 0x2A13A0
  void musicPair(std::int32_t pair);                                             // 0x2A12F0
  // The options' two driver calls (K8 U4, the sound page `sound_setup`): `0x2993E0(ramp, step)` keeps the step as the ramp's setting (the byte at 0x334380 + ramp) and sets the ramp's level to the step's level of its
  // table (`0x294D20`); `0x2993C8(stereo)` sets the stereo word (0 mono: the mixer takes each voice's two levels as their mean). Both last until changed again, a restart included (the game's words are not reset).
  void setOptionLevel(std::int32_t ramp, std::int32_t step);                     // 0x2993E0
  void setStereo(std::int32_t stereo);                                           // 0x2993C8
  // The loader brought in the voice bank of archive entry `entry` (`0x2A00D8`): its groups join the table. False for an entry this sound was not given.
  bool bankLoaded(std::int32_t entry);

  // The music player's calls (docs/status/k8/music-player.md 1). Ramps: `0x294D40` starts a ramp to `target` over `frames`, `0x294D20` sets its level, `0x294E68` reads it; `0x299388` the level the options give
  // it; the level table's words (`0x1E37468`: ramp `ramp`'s step `step`; the bases `0x1E36780` are step 12).
  void rampTo(std::int32_t ramp, std::int32_t target, std::int32_t frames);     // 0x294D40
  void rampSet(std::int32_t ramp, std::int32_t level);                          // 0x294D20
  std::int32_t rampLevelOf(std::int32_t ramp);                                  // 0x294E68
  std::int32_t optionLevelOf(std::int32_t ramp);                                // 0x299388
  std::int32_t rampTableLevel(std::int32_t ramp, std::int32_t step);            // the word 0x1E37468 + step * 4 + ramp * 0x40
  std::int32_t pairPlaying();                                                   // 0x2A0580: the pair's first sound plays
  void reverbDepth(std::int32_t half, std::int32_t first, std::int32_t second, std::int32_t mode) override;   // 0x295C58
  void streamsSetUp();                                                          // 0x2A0E48 (the slots are reopened when every one is idle; else they are left as they are)
  // The music player's banks (`0x2A00D8(entry, 4, 0)` in the preview's load, `0x29FE60(4)` at its end): `bankSetIn` is `bankIn` noted under the load's set; `bankSetOut` takes every bank of the set out.
  void bankSetIn(std::int32_t entry, std::int32_t set);
  void bankSetOut(std::int32_t set);
  // How many banks the set holds (0 for a set never loaded).
  std::size_t banksInSet(std::int32_t set) const {
    const auto found = bankSets_.find(set);
    return found == bankSets_.end() ? 0 : found->second.size();
  }
  // The DJ's clips (`load::loadDjPackage`): the sound ids 0x1F4F to 0x1F94 are entries of the table of sounds whose first word is the clip's place in the package (bytes from its start) and whose second is its
  // blocks of 0x800 bytes, as `0x2A3F70` makes them with the package's address; `soundStart` asks the clip channel for them (`0x2A13F0`) and the host streams that range of the package (host/stream_keys.h).
  void bindDjClips(const std::vector<assets::DjClip>& clips);
  // The music player's banks or DJ package were refused (`makeMenuSound`): the menus' sound works without them, the player's sounds are silent; `playerRefused` says why (empty when the player has its sound).
  void refusePlayer(std::string why) { playerRefused_ = std::move(why); }
  const std::string& playerRefused() const { return playerRefused_; }
  // The attract screens' bank calls (`ScreenSound`): `bankIn` is `bankLoaded` where an entry this sound was not given is a failure (`failure`); `bankOut` puts the entry's sound numbers back to what the
  // menus' own banks make (an empty group where none does), an entry not given a failure too.
  void bankIn(std::int32_t entry) override;
  void bankOut(std::int32_t entry) override;

  // What the first failure was ("" none).
  const std::string& failure() const { return failure_; }
  // The audio hash chain over the blocks since the start, and the count of blocks.
  std::uint64_t hash() const {
    join();
    return mixer_.hash();
  }
  // What the mixer did nothing with (a voice start whose sample no bank gave, ...): zero when every sound the menus asked for was in memory.
  std::uint64_t ignoredByMixer() const {
    join();
    return mixer_.ignored().total();
  }
  // Waits for the tick's block (`endTick` hands it to a worker) and never throws: a block that failed becomes `failure` (logged once) and silences the mixer, as a failure inside a call does. The menus' screen calls it
  // on its leave, before the race's sound writes the same ring; every other public function does it itself.
  void finishBlock() noexcept;
  // A test's way to make the next block fail (the worker's failure path has no other door): the block throws `what` when mixed.
  void failNextBlock(std::string what) { failNext_ = std::move(what); }
  // The counts of what the menus asked: sound starts made (a cue, a start, each sound of a pair) and music starts.
  std::uint64_t cues() const { return cues_; }
  std::uint64_t musicStarts() const { return musicStarts_; }

 private:
  template <class Body>
  void guarded(const char* what, Body&& body);
  // The throwing wait, for the const readers (`hash`, `ignoredByMixer`: a test's, which want the failure said).
  void join() const { worker_.wait(); }
  // Keeps the first failure (logged once) and silences the mixer.
  void fail(const std::string& why) noexcept;
  // One block mixed from `events`; a failure on the caller's thread is kept as `fail` does.
  void mixHere(const sim::Events& events) noexcept;
  // The tick's block is mixed on `worker_` (K10 car selection, as the race's tail): `endTick` hands it the tick's events and returns. Every other touch of the sound (every public function: the calls, the queries, the ring and
  // lane, the hash) first waits for it here, so the mixer, its report and its ring are never touched by two threads; nothing outside this class reaches them. A block rendered into a lane (the race's pause) is mixed on
  // the caller's thread: the race's sound reads that lane.

  sim::SoundData data_;
  std::map<std::uint32_t, std::vector<load::BankGroup>> voiceBanks_;
  std::unique_ptr<sim::SoundState> state_;
  std::array<sim::SoundHandle, 2> pair_{};
  std::map<std::int32_t, std::vector<std::int32_t>> bankSets_;   // the banks `bankSetIn` brought in, by set
  RaceSound mixer_;
  std::string playerRefused_;
  AudioRing* lentRing_ = nullptr;   // the ring given back when `renderInto(nullptr)` ends a lane
  bool inLane_ = false;
  sim::Events pending_;
  core::LibraryRandomStream* random_ = nullptr;
  std::string failure_;
  std::string failNext_;   // a test's injected block failure (`failNextBlock`), spent by the next block
  std::uint64_t cues_ = 0, musicStarts_ = 0;
  mutable TailWorker worker_;   // last: it ends first, after its job, while the mixer the job writes still exists
};

}  // namespace kamata::host
