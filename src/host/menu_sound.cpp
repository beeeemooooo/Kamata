#include "host/menu_sound.h"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "assets/file_system.h"
#include "host/menu_sound_tables.h"
#include "load/dj_package_load.h"
#include "sim/replay_sound_stage.h"
#include "sim/sim_fault.h"
#include "sim/sound_channel_stage.h"
#include "sim/sound_master.h"
#include "sim/sound_ramp_levels.h"
#include "sim/sound_flush_stage.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sound_request.h"
#include "sim/sound_request_stage.h"
#include "sim/sound_stream_setup.h"
#include "sim/sound_start_stage.h"
#include "sim/sound_state_open.h"
#include "sim/sound_stream_flow.h"
#include "sim/sound_stream_step.h"
#include "sim/sound_voice_stage.h"

namespace kamata::host {

namespace {

// What a voice start draws from: the stream lent for the tick (nothing: zero, which no menu bank's start reads, as none has a pitch spread).
class LentRandom {
 public:
  explicit LentRandom(core::LibraryRandomStream* stream) : stream_(stream) {}
  std::uint32_t value() { return stream_ != nullptr ? stream_->value() : 0; }

 private:
  core::LibraryRandomStream* stream_;
};

constexpr std::int32_t kPairPitch = 0x3B44;   // `0x2A0460` starts both of its sounds at this pitch
constexpr std::int32_t kPan = static_cast<std::int32_t>(sim::kRequestPan);   // the middle: every menu sound starts there with flag 1
constexpr std::int32_t kFlag = sim::kRequestFlag;

}  // namespace

SoundWants menuSoundWants() {
  SoundWants wants;
  for (const std::uint32_t bank : load::kMenuBanks) wants.banks.push_back(bank);
  for (std::uint32_t team = 0; team < load::kTeamVoiceBankCount; ++team) wants.banks.push_back(load::kFirstTeamVoiceBank + 2 * team);
  wants.banks.push_back(load::kTitleBank);
  wants.banks.push_back(load::kLogoBank);
  for (const std::uint32_t bank : load::kMusicPlayerBanks) wants.banks.push_back(bank);
  return wants;
}

core::Outcome<std::unique_ptr<MenuSound>> makeMenuSound(assets::GameFiles& game, const assets::ExecutableImage& image) {
  using Result = core::Outcome<std::unique_ptr<MenuSound>>;
  const load::EntryReader readEntry = load::archiveEntryReader(game);
  auto data = load::loadMenuSoundData(image, readEntry);
  if (!data.ok()) return Result::failure("the menus' sound tables: " + data.error);
  std::map<std::uint32_t, std::vector<load::BankGroup>> voiceBanks;
  for (std::uint32_t team = 0; team < load::kTeamVoiceBankCount; ++team) {
    const std::uint32_t bank = load::kFirstTeamVoiceBank + 2 * team;
    auto groups = load::loadBankGroups(bank, readEntry);
    if (!groups.ok()) return Result::failure("the voice bank of team " + std::to_string(team) + ": " + groups.error);
    voiceBanks.emplace(bank, std::move(groups.value));
  }
  for (const std::uint32_t bank : {load::kTitleBank, load::kLogoBank}) {   // the attract screens' banks (playtest 1.3), brought in and out by their screens
    auto groups = load::loadBankGroups(bank, readEntry);
    if (!groups.ok()) return Result::failure("the screens' bank " + std::to_string(bank) + ": " + groups.error);
    voiceBanks.emplace(bank, std::move(groups.value));
  }
  // The music player's banks and DJ package: refused, the menus' sound is made without them (the player's sounds stay silent, `playerRefused`) rather than not at all.
  std::string playerRefused;
  std::map<std::uint32_t, std::vector<load::BankGroup>> playerBanks;
  for (const std::uint32_t bank : load::kMusicPlayerBanks) {
    auto groups = load::loadBankGroups(bank, readEntry);
    if (!groups.ok()) {
      playerRefused = "the music player's bank " + std::to_string(bank) + ": " + groups.error;
      break;
    }
    playerBanks.emplace(bank, std::move(groups.value));
  }
  auto package = load::loadDjPackage(image, game);
  if (playerRefused.empty() && !package.ok()) playerRefused = "the music player's DJ clips: " + package.error;
  SoundWants wants = menuSoundWants();
  if (playerRefused.empty()) {
    voiceBanks.merge(playerBanks);
    wants.clipPackage = package.value.entry;
  } else {
    std::erase_if(wants.banks, [](std::uint32_t bank) { return std::find(load::kMusicPlayerBanks.begin(), load::kMusicPlayerBanks.end(), bank) != load::kMusicPlayerBanks.end(); });
  }
  auto assets = loadSoundAssets(game, wants);
  if (!assets.ok()) return Result::failure("the menus' sound assets: " + assets.error);
  auto sound = std::make_unique<MenuSound>(std::move(data.value), std::move(voiceBanks), std::move(assets.value));
  if (playerRefused.empty()) sound->bindDjClips(package.value.clips);
  else sound->refusePlayer(playerRefused);
  return Result::success(std::move(sound));
}

core::Outcome<std::unique_ptr<MenuSound>> makeMenuSound(const std::filesystem::path& disc) {
  using Result = core::Outcome<std::unique_ptr<MenuSound>>;
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) return Result::failure("the menus' sound: the disc: " + game.error);
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) return Result::failure("the menus' sound: the executable: " + bytes.error);
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) return Result::failure("the menus' sound: the executable: " + image.error);
  return makeMenuSound(*game.value, image.value);
}

MenuSound::MenuSound(sim::SoundData data, std::map<std::uint32_t, std::vector<load::BankGroup>> voiceBanks, SoundAssets assets)
    : data_(std::move(data)), voiceBanks_(std::move(voiceBanks)), mixer_(std::move(assets)) {
  restart();
}

void MenuSound::fail(const std::string& why) noexcept {
  if (failure_.empty()) {
    failure_ = why;
    std::fprintf(stderr, "menus: sound: %s\n", failure_.c_str());
  }
  mixer_.stopAll();   // (the worker's block is over: nothing else touches the mixer)
}

void MenuSound::finishBlock() noexcept {
  try {
    join();
  } catch (const std::exception& error) {
    fail(std::string("the tick's block: ") + error.what());
  } catch (...) {
    fail("the tick's block: an unknown failure");
  }
}

void MenuSound::mixHere(const sim::Events& events) noexcept {
  try {
    mixer_.step(events);
  } catch (const std::exception& error) {
    fail(std::string("the tick's block: ") + error.what());
  } catch (...) {
    fail("the tick's block: an unknown failure");
  }
}

template <class Body>
void MenuSound::guarded(const char* what, Body&& body) {
  finishBlock();   // (every call, query and the tick's start read or write what the last block's mix may still be writing)
  if (!failure_.empty()) return;
  try {
    body();
  } catch (const sim::SimFault& fault) {
    failure_ = std::string(what) + ": " + fault.what();
    mixer_.stopAll();
  }
}

void MenuSound::restart() {
  finishBlock();
  failure_.clear();
  state_ = std::make_unique<sim::SoundState>();
  pair_ = {};
  bankSets_.clear();   // (the set-up's groups are the menus' banks')
  pending_.clear();
  mixer_.stopAll();
  guarded("the sound's set-up", [&] { sim::openSoundState(*state_, data_); });
}

void MenuSound::renderInto(std::vector<std::int16_t>* lane) {
  finishBlock();
  if (lane != nullptr) {
    if (!inLane_) lentRing_ = mixer_.output();
    inLane_ = true;
    mixer_.dropOutput();
    mixer_.captureInto(lane);
    return;
  }
  if (!inLane_) return;
  inLane_ = false;
  mixer_.captureInto(nullptr);
  if (lentRing_ != nullptr) mixer_.borrowOutput(*lentRing_);
  lentRing_ = nullptr;
}

void MenuSound::stopAll() {
  finishBlock();
  pending_.clear();
  mixer_.stopAll();
}

void MenuSound::beginTick() {
  guarded("the tick's streams and flush", [&] {
    sim::stepSoundStreams(*state_, data_, mixer_.progress(), pending_);
    MenuSoundTables tables(*state_, data_, pair_);   // the flush reads the voices' owners, which may be the pair's handles
    sim::flushSound(tables, mixer_.report(), tables.panTable(), [&](const sim::SoundEvent& event) { pending_.sound.push_back(event); });
  });
}

void MenuSound::endTick() {
  finishBlock();
  // After a failure the events are dropped with the state: the block is silence (the mixer was stopped by the failure).
  auto events = std::make_shared<sim::Events>(failure_.empty() ? std::move(pending_) : sim::Events{});
  pending_.clear();   // (a moved-from container is empty in practice; this makes it so)
  if (inLane_) {   // a block into the race's pause lane is read by the race's sound: mixed here, before it can be
    mixHere(*events);
    return;
  }
  // The block is mixed on the worker; the events go with it, and the next touch of this sound waits for it.
  worker_.submit([this, events, injected = std::move(failNext_)] {
    if (!injected.empty()) throw std::runtime_error(injected);
    mixer_.step(*events);
  });
  failNext_.clear();
}

void MenuSound::cue(std::int32_t sound, std::int32_t volume, std::int32_t ramp) {
  guarded("a cue", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    LentRandom random(random_);
    sim::startSound(tables, sound, sim::kNoGivenPitch, volume & 0xFFFF, kPan, kFlag, sim::HandleRef{0}, ramp, random, tables.panTable());
    ++cues_;
  });
}

bool MenuSound::soundStart(std::int32_t id, std::int32_t volume, std::int32_t ramp) {
  bool made = false;
  guarded("a sound start", [&] {
    const sim::SoundRoute route = sim::routeOfSoundId(id);
    if (route == sim::SoundRoute::Queue) return;   // the queue: no menu asks for it
    MenuSoundTables tables(*state_, data_, pair_);
    if (route == sim::SoundRoute::AskSecondChannel) {   // a DJ clip (0x2A13F0): the clip channel restarts with the entry's place and blocks
      const sim::SoundEntry& entry = tables.entry(id);
      const sim::ChannelCall call{sim::restartCurrentChannel(tables, sim::ChannelRestart::Source::GameMemory, entry.firstWord, entry.secondWord)};
      sim::applyChannelCall(tables, call, [&](const sim::SoundEvent& event) { pending_.sound.push_back(event); });
      ++cues_;
      made = true;
      return;
    }
    LentRandom random(random_);
    sim::startSoundOnVoice(tables, id, static_cast<std::uint32_t>(volume) & 0xFFFFu, ramp, random, tables.panTable());
    ++cues_;
    made = true;
  });
  return made;
}

std::int32_t MenuSound::playing() {
  std::int32_t result = 0;   // after a failure nothing plays: a screen that waits for the end of a cue goes on
  guarded("the playing query", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    const std::uint32_t word = tables.handle(tables.gameHandle()).word;
    const bool handlePlaying = (word & sim::kHandlePlaying) != 0;
    result = (!handlePlaying && sim::channelStateAt(tables, tables.globals().currentChannel) == 2) ? 0 : 1;   // 0x2A0818: 0 only when nothing plays on the handle and the clip channel is idle
  });
  return result;
}

void MenuSound::stopGameSound() {
  guarded("a stop", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    (void)sim::stopCurrentSound(tables);   // the clip channel's stop request has nothing to stop here: the menus play no clip
  });
}

void MenuSound::clearRequests() {
  guarded("a request reset", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    sim::clearSoundRequests(tables);
  });
}

void MenuSound::startPair(std::int32_t first, std::int32_t second, std::int32_t volume, std::int32_t secondVolume, std::int32_t ramp) {
  guarded("a voice pair", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    LentRandom random(random_);
    const std::int32_t level = volume & 0xFFFF;
    const std::int32_t secondLevel = secondVolume & 0xFFFF;
    sim::startSound(tables, first, kPairPitch, level, kPan, kFlag, kMenuPairFirstHandle, ramp, random, tables.panTable());
    if ((tables.handle(kMenuPairFirstHandle).word & sim::kHandleHolds) != 0)
      sim::setVoicePair(tables, sim::heldVoice(tables.handle(kMenuPairFirstHandle).word), static_cast<std::uint16_t>(level >> 2), 0, tables.panTable());
    sim::startSound(tables, second, kPairPitch, secondLevel, kPan, kFlag, kMenuPairSecondHandle, ramp, random, tables.panTable());
    if ((tables.handle(kMenuPairSecondHandle).word & sim::kHandleHolds) != 0)
      sim::setVoicePair(tables, sim::heldVoice(tables.handle(kMenuPairSecondHandle).word), 0, static_cast<std::uint16_t>(secondLevel >> 2), tables.panTable());
    cues_ += 2;
  });
}

void MenuSound::stopPair() {
  guarded("a voice pair's stop", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    (void)sim::stopHandleAt(tables, kMenuPairFirstHandle);
    (void)sim::stopHandleAt(tables, kMenuPairSecondHandle);
  });
}

void MenuSound::fadeRamp(std::int32_t ramp, std::int32_t frames) {
  guarded("a ramp's fade", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    sim::fadeSoundRamp(tables, ramp, frames);
  });
}

void MenuSound::raiseRamp(std::int32_t ramp, std::int32_t frames) {
  guarded("a ramp's raise", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    sim::raiseSoundRamp(tables, data_.rampLevels, ramp, frames);
  });
}

void MenuSound::musicStart(std::int32_t id, bool paused) {
  guarded("a music start", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    sim::startMusicStream(tables, data_.streams, id, paused, tables.panTable(), [&](const sim::SoundEvent& event) { pending_.sound.push_back(event); });
    ++musicStarts_;
  });
}

std::int32_t MenuSound::musicQuery() {
  std::int32_t id = sim::kNoStream;
  guarded("the music query", [&] { id = state_->streams.streamId; });
  return id;
}

std::int32_t MenuSound::musicReady() {
  std::int32_t ready = 1;
  guarded("the music's ready query", [&] {
    // 0x298180: ready unless a disc read of the pair is pending or in progress and neither read has finished (the word 0x335044 is assumed 0).
    const std::array<std::int32_t, 2>& read = state_->streams.discRead;
    const bool pending = read[0] != -2 || read[1] != -2;
    if (pending && read[0] != 1 && read[1] != 1) ready = 0;
  });
  return ready;
}

void MenuSound::musicGo() {
  guarded("the music's go", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    sim::runMusicStream(tables, [&](const sim::SoundEvent& event) { pending_.sound.push_back(event); });
  });
}

void MenuSound::musicStop() {
  guarded("a music stop", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    sim::stopMusicStream(tables, [&](const sim::SoundEvent& event) { pending_.sound.push_back(event); });
  });
}

void MenuSound::musicPair(std::int32_t pair) {
  guarded("a music pair", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    sim::chooseMusicPair(tables, pair, [&](const sim::SoundEvent& event) { pending_.sound.push_back(event); });
  });
}

void MenuSound::setOptionLevel(std::int32_t ramp, std::int32_t step) {
  guarded("an option level", [&] {
    if (ramp < 0 || static_cast<std::size_t>(ramp) >= sim::kLevelRamps) throw sim::SimFault("an option level for a ramp the options do not set");
    data_.rampLevels.selector[static_cast<std::size_t>(ramp)] = static_cast<std::uint8_t>(step);   // the game stores the byte as given
    MenuSoundTables tables(*state_, data_, pair_);
    sim::setRampLevel(tables, ramp, sim::rampLevel(data_.rampLevels, ramp));
  });
}

void MenuSound::setStereo(std::int32_t stereo) {
  guarded("the stereo word", [&] {
    data_.stereo = stereo != 0 ? 1u : 0u;   // `0x2993C8`: 0 clears the word, anything else sets it to 1 (`0x296E98`)
    MenuSoundTables tables(*state_, data_, pair_);
    tables.globals().stereo = data_.stereo;
  });
}

bool MenuSound::bankLoaded(std::int32_t entry) {
  const auto found = voiceBanks_.find(static_cast<std::uint32_t>(entry));
  if (found == voiceBanks_.end()) return false;
  guarded("a bank's groups", [&] {
    for (const load::BankGroup& g : found->second) {
      if (g.sound >= state_->groups.size()) throw sim::SimFault("a bank's sound number is past the table of groups");
      state_->groups[g.sound] = g.group;
    }
  });
  return true;
}

void MenuSound::bankIn(std::int32_t entry) {
  guarded("a bank's load", [&] {
    const auto found = voiceBanks_.find(static_cast<std::uint32_t>(entry));
    if (found == voiceBanks_.end()) throw sim::SimFault("the bank " + std::to_string(entry) + " was not given to the menus' sound");
    for (const load::BankGroup& g : found->second) {
      if (g.sound >= state_->groups.size()) throw sim::SimFault("a bank's sound number is past the table of groups");
      state_->groups[g.sound] = g.group;
    }
  });
}

void MenuSound::bankOut(std::int32_t entry) {
  guarded("a bank's release", [&] {
    const auto found = voiceBanks_.find(static_cast<std::uint32_t>(entry));
    if (found == voiceBanks_.end()) throw sim::SimFault("the bank " + std::to_string(entry) + " was not given to the menus' sound");
    for (const load::BankGroup& g : found->second) {
      if (g.sound >= state_->groups.size() || g.sound >= data_.groups.size()) throw sim::SimFault("a bank's sound number is past the table of groups");
      state_->groups[g.sound] = data_.groups[g.sound];   // what the menus' own banks make there (an empty group when none does)
    }
  });
}

void MenuSound::rampTo(std::int32_t ramp, std::int32_t target, std::int32_t frames) {
  guarded("a ramp's start", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    sim::startSoundRamp(tables, ramp, static_cast<std::uint32_t>(target) & 0xFFFFu, frames);
  });
}

void MenuSound::rampSet(std::int32_t ramp, std::int32_t level) {
  guarded("a ramp's level", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    sim::setRampLevel(tables, ramp, static_cast<std::uint16_t>(level));
  });
}

std::int32_t MenuSound::rampLevelOf(std::int32_t ramp) {
  std::int32_t level = 0;   // after a failure every ramp reads as down: a wait for a fade goes on
  guarded("a ramp's level query", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    level = sim::rampLevel(tables, ramp);
  });
  return level;
}

std::int32_t MenuSound::optionLevelOf(std::int32_t ramp) {
  std::int32_t level = 0;
  guarded("an option level query", [&] { level = sim::rampLevel(data_.rampLevels, ramp); });
  return level;
}

std::int32_t MenuSound::rampTableLevel(std::int32_t ramp, std::int32_t step) {
  std::int32_t level = 0;
  guarded("a level table's word", [&] {
    if (ramp < 0 || static_cast<std::size_t>(ramp) >= sim::kLevelRamps || step < 0 || static_cast<std::size_t>(step) >= sim::kLevelSteps) throw sim::SimFault("a level table's word beyond the tables");
    level = data_.rampLevels.table[static_cast<std::size_t>(ramp)][static_cast<std::size_t>(step)];
  });
  return level;
}

std::int32_t MenuSound::pairPlaying() {
  std::int32_t playing = 0;
  guarded("the pair's query", [&] { playing = (pair_[0].word & sim::kHandlePlaying) != 0 ? 1 : 0; });   // 0x2A0580: bit 1 of the first handle's word
  return playing;
}

std::int32_t MenuSound::pairHandle() {
  std::int32_t handle = 0;
  guarded("the pair's handle", [&] { handle = static_cast<std::int32_t>((pair_[1].word >> 2) & 0x3Fu); });
  return handle;
}

void MenuSound::reverbDepth(std::int32_t half, std::int32_t first, std::int32_t second, std::int32_t mode) {
  guarded("a reverb depth", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    sim::setReverbDepth(tables.reverb(half), static_cast<std::int16_t>(first), static_cast<std::int16_t>(second), static_cast<std::uint32_t>(mode));
  });
}

void MenuSound::streamsSetUp() {
  guarded("the streams' set-up", [&] {
    MenuSoundTables tables(*state_, data_, pair_);
    if (!sim::everyStreamIdle(tables.streams())) return;   // the driver's stop of a playing slot is not carried (sound_stream_setup.h): the slots the set-up opened stay as they are
    if (!sim::reopenStreams(tables)) throw sim::SimFault("the streams' set-up found no free slot");
  });
}

void MenuSound::bankSetIn(std::int32_t entry, std::int32_t set) {
  bankIn(entry);
  if (failure_.empty()) bankSets_[set].push_back(entry);
}

void MenuSound::bankSetOut(std::int32_t set) {
  const auto found = bankSets_.find(set);
  if (found == bankSets_.end()) return;
  const std::vector<std::int32_t> entries = std::move(found->second);
  bankSets_.erase(found);
  for (const std::int32_t entry : entries) bankOut(entry);
}

void MenuSound::bindDjClips(const std::vector<assets::DjClip>& clips) {
  guarded("the DJ's clips", [&] {
    for (std::size_t i = 0; i < clips.size(); ++i) {
      const std::size_t at = static_cast<std::size_t>(sim::kSecondChannelFunctionFrom - sim::kSoundTableFirstId) + i;
      if (at >= data_.entries.size()) throw sim::SimFault("a DJ clip past the table of sounds");
      data_.entries[at] = sim::SoundEntry{.firstWord = clips[i].offset, .secondWord = clips[i].blocks(), .uncuttable = 0, .ageLimit = 0, .waitLimit = 0};
    }
    mixer_.bindClipPackage();
  });
}

}  // namespace kamata::host
