#include "ui/menu/screens/music_room/music_room_kit_sound.h"

namespace kamata::ui::menu::music_room {

namespace {

constexpr Site kPlayer = 0x2A5C70;   // the site every call carries
constexpr std::int32_t kMusicRamp = 2, kCeilingStep = 15;   // 0x1E37524 is ramp 2's level table at step 15

}  // namespace

std::int32_t KitRoomSound::call(SoundFn fn, std::initializer_list<std::int32_t> args) { return kit_.sound(kPlayer, fn, args); }

void KitRoomSound::rampTo(std::int32_t ramp, std::int32_t target, std::int32_t frames) { call(SoundFn::RampTo, {ramp, target, frames}); }
void KitRoomSound::rampSet(std::int32_t ramp, std::int32_t level) { call(SoundFn::RampSet, {ramp, level}); }
std::int32_t KitRoomSound::rampLevel(std::int32_t ramp) { return call(SoundFn::RampLevel, {ramp}); }
std::int32_t KitRoomSound::optionLevel(std::int32_t ramp) { return call(SoundFn::RampOptionLevel, {ramp}); }
std::int32_t KitRoomSound::levelWord(std::int32_t index) { return call(SoundFn::RampBase, {index}); }
std::int32_t KitRoomSound::musicCeiling() { return call(SoundFn::RampTableLevel, {kMusicRamp, kCeilingStep}); }
std::int32_t KitRoomSound::startPair(std::int32_t first, std::int32_t second, std::int32_t volume, std::int32_t secondVolume, std::int32_t ramp) {
  return call(SoundFn::Fn2A0460, {first, second, volume, secondVolume, ramp});
}
bool KitRoomSound::pairPlaying(std::int32_t handle) { return call(SoundFn::PairPlaying, {handle}) != 0; }
void KitRoomSound::stopPair() { call(SoundFn::Fn2A0558, {}); }
void KitRoomSound::stopGameSound() { call(SoundFn::Fn2A0898, {}); }
bool KitRoomSound::playing() { return call(SoundFn::Playing, {}) != 0; }
void KitRoomSound::soundStart(std::int32_t id, std::int32_t volume, std::int32_t ramp) { call(SoundFn::SoundStart, {id, volume, ramp}); }
void KitRoomSound::musicStart(std::int32_t stream, bool paused) { call(SoundFn::MusicStart, {stream, paused ? 1 : 0}); }
bool KitRoomSound::musicReady() { return call(SoundFn::MusicReady, {}) != 0; }
void KitRoomSound::musicGo() { call(SoundFn::MusicGo, {}); }   // 0x2A1360
void KitRoomSound::musicStop() { call(SoundFn::MusicStop, {}); }
bool KitRoomSound::clipBufferHeld() { return call(SoundFn::ClipBuffer, {}) != 0; }
void KitRoomSound::clipBufferTake(std::int32_t pages, std::int32_t kind) { call(SoundFn::Fn2A0F88, {pages, kind}); }
void KitRoomSound::streamsSetUp(std::int32_t word) { call(SoundFn::Fn2A0E48, {word}); }
void KitRoomSound::reverbDepth(std::int32_t half, std::int32_t first, std::int32_t second, std::int32_t mode) { call(SoundFn::ReverbDepth, {half, first, second, mode}); }
void KitRoomSound::streamWait() { kit_.loader(kPlayer, LoaderFn::StreamWait, {}); }
void KitRoomSound::stopVoices(std::int32_t mask) { call(SoundFn::StopVoices, {mask}); }
void KitRoomSound::releaseBanks(std::int32_t set) { call(SoundFn::BankSetRelease, {set}); }
std::int32_t KitRoomSound::random() { return static_cast<std::int32_t>(kit_.context().services.random(kPlayer)); }

}  // namespace kamata::ui::menu::music_room
