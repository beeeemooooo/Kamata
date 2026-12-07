#pragma once
// The music player's preview load (docs/status/k8/music-player.md; docs/behaviour/menus/music_player_room.md 1): what the race loader `0x217678` does in mode 8 with hub +0xC = 1 while screen 0B's hand-off
// (state 3) polls it. The host's answer to `LoaderFn::RaceLoad`, in the game's order: the first poll starts the preview's race load (`DemoSource::beginPreview`: the demo of the menus' course group at the chosen
// time of day); the polls answer busy until the race is loaded, then the loader's player step `0x2A4858` starts (the music's ramp 2 to 0 over 0x28 frames) and the polls answer busy until the ramp is at 0; then the
// rest of `0x2A4858` runs on the menus' sound (the music stops, the race's bank set 3 goes, the player's banks come in under set 4) and the race is put in place (`finish`): done. The hand-off's own sound reset
// (state 1: the music stop, the set 3 release) came before the first poll, as in the game, which makes both twice. The player's words are reset by the caller (`music_room::prepareVisit`).
#include <cstdint>
#include <string>

#include "host/demo_source.h"
#include "host/menu_sound.h"

namespace kamata::host {

class MusicPlayerPreview {
 public:
  enum class Poll : std::uint8_t { Busy, Ready, Failed };

  // `demos` holds the preview's race (the attract's source); `sound` is the menus' (null: no sound calls).
  MusicPlayerPreview(DemoSource& demos, MenuSound* sound) : demos_(demos), sound_(sound) {}

  // One poll of the hand-off. `Failed` (said in `failure`): the source has no preview of the group, or its load failed; the menus then go on without the player, as a run with no player does.
  Poll poll(std::int32_t group, std::int32_t timeOfDay);
  const std::string& failure() const { return failure_; }
  // The player's preview is over (or was never entered): the source drops it, the next hand-off loads it again.
  void end();
  bool ready() const { return ready_; }

 private:
  void bringBanks(std::int32_t timeOfDay);

  DemoSource& demos_;
  MenuSound* sound_;
  bool started_ = false;
  bool ramping_ = false;   // the race is loaded and the music's ramp was started
  bool ready_ = false;
  std::string failure_;
};

}  // namespace kamata::host
