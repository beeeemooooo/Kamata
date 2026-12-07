#include "ui/menu/kit/ext/race_handoff.h"

namespace kamata::ui::menu::kit::ext {

namespace {

// `0x29A5F8`, by its calls' return addresses: the queue reset `0x2A06B8`, the music stop `0x2A13A0`, the stream wait `0x29A508`, the stream voices' stop `0x298C38(0xFF)`; its tail `0x29FE18` is the driver's
// flush (no call of the sound's).
constexpr Site kResetQueue = 0x29A608, kResetMusic = 0x29A610, kStreamWait = 0x29A618, kResetVoices = 0x29A620;
// `0x2997F8`: `0x29FE18`, the release of the race's bank set `0x29FE60(3)`, and the answer 1 (its only one).
constexpr Site kRaceBanksOut = 0x299810;
constexpr std::int32_t kRaceBankSet = 3, kAllStreamVoices = 0xFF;

}  // namespace

void soundReset(MenuKit& kit) {
  kit.sound(kResetQueue, SoundFn::Fn2A06B8, {});
  kit.sound(kResetMusic, SoundFn::MusicStop, {});
  kit.loader(kStreamWait, LoaderFn::StreamWait, {});
  kit.sound(kResetVoices, SoundFn::StopVoices, {kAllStreamVoices});
}

bool streamsQuiet(MenuKit& kit) {
  kit.sound(kRaceBanksOut, SoundFn::BankSetRelease, {kRaceBankSet});
  return true;
}

}  // namespace kamata::ui::menu::kit::ext
