#include "host/music_player_preview.h"

#include "load/sound_load.h"

namespace kamata::host {

namespace {

constexpr std::int32_t kMusicRamp = 2, kFadeFrames = 0x28;   // 0x2A4858 state 0: ramp 2 to 0 over 0x28 frames
constexpr std::int32_t kRaceBankSet = 3, kPlayerBankSet = 4;
constexpr std::int32_t kNightTime = 2;   // the third time of day takes the night's pair of banks

}  // namespace

// 0x2A3E98: 0x3DF and 0x3E1 (0x3E3 and 0x3E5 at night), then 0x3E7 and 0x3E9, each `0x2A00D8(entry, 4, 0)`.
// A menus' sound made without the player's banks (`MenuSound::playerRefused`) loads none: `bankIn` refuses a bank it was not given, and a refused call would silence the menus' sound.
void MusicPlayerPreview::bringBanks(std::int32_t timeOfDay) {
  if (!sound_->playerRefused().empty()) return;
  const auto& banks = load::kMusicPlayerBanks;
  const bool night = timeOfDay == kNightTime;
  for (const std::uint32_t entry : {night ? banks[2] : banks[0], night ? banks[3] : banks[1], banks[4], banks[5]}) sound_->bankSetIn(static_cast<std::int32_t>(entry), kPlayerBankSet);
}

MusicPlayerPreview::Poll MusicPlayerPreview::poll(std::int32_t group, std::int32_t timeOfDay) {
  if (ready_) return Poll::Ready;
  if (!failure_.empty()) return Poll::Failed;
  if (!started_) {
    if (!demos_.beginPreview(group, timeOfDay)) {
      failure_ = "the music player has no preview of the course group " + std::to_string(group);
      return Poll::Failed;
    }
    started_ = true;
  }
  if (!ramping_) {   // the loader reaches the player's step (`0x2A4858`) once the race is loaded: its state 0 starts the ramp
    if (!demos_.poll()) return Poll::Busy;
    ramping_ = true;
    if (sound_ != nullptr) sound_->rampTo(kMusicRamp, 0, kFadeFrames);
  }
  if (sound_ != nullptr && sound_->rampLevelOf(kMusicRamp) != 0) return Poll::Busy;   // the game waits with no limit too: a ramp to 0 over 0x28 frames always gets there
  if (const core::Status put = demos_.finish(); !put.ok()) {
    failure_ = "the music player's preview did not load: " + put.error;
    demos_.endPreview();
    started_ = false;   // (dropped here: `end` does not drop it again)
    return Poll::Failed;
  }
  if (sound_ != nullptr) {   // 0x2A4858's end: the music stops (`0x2A13A0`), the race's set goes (`0x29FE60(3)`), the player's banks come in
    sound_->musicStop();
    sound_->bankSetOut(kRaceBankSet);
    bringBanks(timeOfDay);
  }
  ready_ = true;
  return Poll::Ready;
}

// A preview that never came in place (a failed load) gives the menus' music its level back, if the load had got as far as lowering it.
void MusicPlayerPreview::end() {
  if (ramping_ && !ready_ && sound_ != nullptr) sound_->rampTo(kMusicRamp, sound_->optionLevelOf(kMusicRamp), kFadeFrames);
  if (started_) demos_.endPreview();
  started_ = false;
  ramping_ = false;
  ready_ = false;
  failure_.clear();
}

}  // namespace kamata::host
