#pragma once
// The machine's sound and `rand` (music_room_machine.h, `MusicRoomSound`) over the menus' services (`MenuServices`, through the kit): one game function, one `SoundFn` (or the loader's stream wait), with the
// arguments the game passes. The calls carry one site, the player's function `0x2A5C70` (the machine's calls are its callees' and the host does not tell them apart).
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/screens/music_room/music_room_machine.h"

namespace kamata::ui::menu::music_room {

class KitRoomSound final : public MusicRoomSound {
 public:
  explicit KitRoomSound(MenuKit& kit) : kit_(kit) {}

  void rampTo(std::int32_t ramp, std::int32_t target, std::int32_t frames) override;
  void rampSet(std::int32_t ramp, std::int32_t level) override;
  std::int32_t rampLevel(std::int32_t ramp) override;
  std::int32_t optionLevel(std::int32_t ramp) override;
  std::int32_t levelWord(std::int32_t index) override;
  std::int32_t musicCeiling() override;
  std::int32_t startPair(std::int32_t first, std::int32_t second, std::int32_t volume, std::int32_t secondVolume, std::int32_t ramp) override;
  bool pairPlaying(std::int32_t handle) override;
  void stopPair() override;
  void stopGameSound() override;
  bool playing() override;
  void soundStart(std::int32_t id, std::int32_t volume, std::int32_t ramp) override;
  void musicStart(std::int32_t stream, bool paused) override;
  bool musicReady() override;
  void musicGo() override;
  void musicStop() override;
  bool clipBufferHeld() override;
  void clipBufferTake(std::int32_t pages, std::int32_t kind) override;
  void streamsSetUp(std::int32_t word) override;
  void reverbDepth(std::int32_t half, std::int32_t first, std::int32_t second, std::int32_t mode) override;
  void streamWait() override;
  void stopVoices(std::int32_t mask) override;
  void releaseBanks(std::int32_t set) override;
  std::int32_t random() override;

 private:
  std::int32_t call(SoundFn fn, std::initializer_list<std::int32_t> args);
  MenuKit& kit_;
};

}  // namespace kamata::ui::menu::music_room
