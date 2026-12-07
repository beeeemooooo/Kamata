#include "ui/menu/screens/music_room/music_room_machine.h"

#include <cstring>

namespace kamata::ui::menu::music_room {

namespace {

// ---- The game's numbers ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::int32_t kTopIdle = 0, kTopRunning = 10, kTopAnswered = 0x14;
constexpr std::int32_t kStateSetUp = 3, kStateIntro = 4, kStateTracks = 5, kStateLeaving = 6, kStateChanged = 7, kStateCueDelay = 8, kStateCueWait = 9;
constexpr std::int32_t kStreamModeRunning = 3, kStreamModeOff = 0xFF;
constexpr std::int32_t kListASize = 14, kListBSize = 15;
constexpr std::int32_t kIntroFirst = 0x32, kIntroSecond = 0x33, kTrackPairFirst = 0x34, kTrackPairSecond = 0x35;
constexpr std::int32_t kFullVolume = 0xFFFF, kVoiceRamp = 1;
constexpr std::int32_t kGoodbyeCue = 0x38, kChangeCueFirst = 0x39;
constexpr std::int32_t kNameClips = 0x1F4F, kStingClips = 0x1F59, kListAClips = 0x1F74, kListBClips = 0x1F65, kOutroClips = 0x1F82;
constexpr std::int32_t kStingCount = 12, kOutroCount = 0x13;
constexpr std::int32_t kMusicRamp = 2, kEffectsRamp = 0, kVoicesRamp = 1;
constexpr std::int32_t kMusicLoud = 16000, kMusicUnder = 24000;
constexpr std::int32_t kClipPages = 0x40, kClipKind = 2, kStreamsWord = 0xEB3;
constexpr float kVoiceScale = 0.8f;   // the float at gp - 0x6C94 (0x3339DC)
constexpr std::uint32_t kCounterCap = 0xFFFFFFF;
constexpr std::uint32_t kLoadingFlag = 0;   // 0x334DF4, the loading flag the counter adds: 0 while the player runs (nothing loads)
constexpr std::int32_t kPanelFull = 0x3C, kHelpFull = 0xF;
constexpr std::int32_t kChangeCueAfter = 0x59;

// ---- The track table ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
const MusicTrack& rowOf(const MusicRoomTracks& tracks, std::int32_t track) { return tracks.rows[static_cast<std::size_t>(track) % kMaxTracks]; }

// ---- Small game functions --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// 0x2A4CF0 and 0x2A4D08: the panel fades in (from nothing) or out (from full).
void panelFadeIn(MusicRoom& room) {
  if (room.panelFade == 0) room.panelStep = 1;
}
void panelFadeOut(MusicRoom& room) {
  if (room.panelFade == kPanelFull) room.panelStep = -1;
}

// 0x2A4158: the list of `n` clips in order, then each place swapped with a place the library's `rand` picks.
void shuffle(std::array<std::uint8_t, 16>& list, std::int32_t n, MusicRoomSound& sound) {
  for (std::int32_t i = 0; i < n; ++i) list[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
  for (std::int32_t i = 0; i < n; ++i) {
    const std::int32_t other = sound.random() % n;
    const std::uint8_t held = list[static_cast<std::size_t>(i)];
    list[static_cast<std::size_t>(i)] = list[static_cast<std::size_t>(other)];
    list[static_cast<std::size_t>(other)] = held;
  }
}

// 0x2A4208 and 0x2A4240: the next clip of each list, round and round.
std::int32_t nextListA(MusicRoom& room) {
  if (++room.listAIndex > kListASize - 1) room.listAIndex = 0;
  return room.listA[static_cast<std::size_t>(room.listAIndex)] + kListAClips;
}
std::int32_t nextListB(MusicRoom& room) {
  if (++room.listBIndex > kListBSize - 1) room.listBIndex = 0;
  return room.listB[static_cast<std::size_t>(room.listBIndex)] + kListBClips;
}

// 0x2A4328: the track's stream started paused; the track is the one playing and its chain starts again.
void playTrack(MusicRoom& room, const MusicRoomTracks& tracks, std::int32_t track, MusicRoomSound& sound) {
  sound.musicStart(rowOf(tracks, track).stream, true);
  room.track = track;
  room.trackState = 0;
}

// 0x2A4360's and 0x2A47E0's stop of what plays: (the music's level to 0,) the game's sound and the DJ's pair.
void stopSpeech(MusicRoomSound& sound) {
  sound.stopGameSound();
  sound.stopPair();
}

// 0x2A4030: Circle. Leaves from the intro on (not while leaving): the speech stops, the music fades out over 0xB4 frames and the goodbye cue plays.
void leave(MusicRoom& room, MusicRoomSound& sound) {
  if (room.state <= 1 || room.state == kStateLeaving) return;
  stopSpeech(sound);
  sound.rampTo(kMusicRamp, 0, 0xB4);
  sound.soundStart(kGoodbyeCue, kFullVolume, kVoiceRamp);
  room.state = kStateLeaving;
  room.track = -1;
}

// 0x2A47E0 (`previous`) and 0x2A4768: Left and Right, while the tracks play or after a change: the speech stops, the music fades out over 0x78 frames and the other track starts paused.
std::int32_t changeTrack(MusicRoom& room, const MusicRoomTracks& tracks, bool previous, MusicRoomSound& sound) {
  if (room.track >= 0 && (room.state == kStateTracks || room.state > kStateLeaving)) {
    room.state = kStateChanged;
    stopSpeech(sound);
    sound.rampTo(kMusicRamp, 0, 0x78);
    playTrack(room, tracks, previous ? previousTrack(tracks, room.track) : nextTrack(tracks, room.track), sound);
  }
  return room.track;
}

// ---- 0x2A4360: the track's chain -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The common endings of the chain's cases (the decompile's labels): `advance` the next state with the counter at 0, `advanceKeep` the next state alone.
void advance(MusicRoom& room) {
  room.counter = 0;
  ++room.trackState;
}
void advanceKeep(MusicRoom& room) { ++room.trackState; }

// A clip started (`0x2A0A50`), the counter at 0, the next state.
void startClip(MusicRoom& room, std::int32_t id, MusicRoomSound& sound) {
  sound.soundStart(id, kFullVolume, kVoiceRamp);
  advance(room);
}

// The wait states: on when the speech has ended.
void waitSpeech(MusicRoom& room, MusicRoomSound& sound) {
  if (!sound.playing()) advance(room);
}

// A list clip (states 9 and 0xC): started, then waited for in the same call.
void startListClip(MusicRoom& room, std::int32_t id, MusicRoomSound& sound) {
  startClip(room, id, sound);
  waitSpeech(room, sound);
}

// After `ticks`: the next state with the counter at 0.
void delay(MusicRoom& room, std::uint32_t ticks) {
  if (room.counter >= ticks) advance(room);
}

// State 0: the stream ready, the panel in, the music on and up, the effects down.
void trackReady(MusicRoom& room, MusicRoomSound& sound) {
  if (!sound.musicReady()) return;
  panelFadeIn(room);
  sound.musicGo();
  sound.rampTo(kMusicRamp, kMusicLoud, 0x1E);
  sound.rampTo(kEffectsRamp, 0, 0x1E);
  advance(room);
}

// State 3: the track's duration. With repeat: fade out and start it again (state 99); else the music goes under the DJ's outro.
void trackPlays(MusicRoom& room, const MusicRoomTracks& tracks, std::int32_t request, MusicRoomSound& sound) {
  if (room.counter < static_cast<std::uint32_t>(rowOf(tracks, request).duration)) return;
  if (room.repeat != 0) {
    room.counter = 0;
    room.trackState = 99;
    sound.rampTo(kMusicRamp, 0, 0xB4);
    return;
  }
  sound.rampTo(kMusicRamp, kMusicUnder, 0x78);
  sound.rampTo(kEffectsRamp, sound.levelWord(0), 0x78);
  advance(room);
}

// State 0xE: one chatter clip done; more go back to state 9.
void chatterDone(MusicRoom& room) {
  if (room.counter < 0x14) return;
  if (--room.chatter == 0) ++room.trackState;
  else room.trackState = 9;
}

// State 0x12: the music fades out and a change cue plays.
void outroCue(MusicRoom& room, MusicRoomSound& sound) {
  sound.rampTo(kMusicRamp, 0, 0xB4);
  sound.soundStart(room.cueCount % 3 + kChangeCueFirst, kFullVolume, kVoiceRamp);
  ++room.cueCount;
  advance(room);
}

// State 99 (repeat): after 0xB4, the same track again.
void restartTrack(MusicRoom& room, const MusicRoomTracks& tracks, std::int32_t request, MusicRoomSound& sound) {
  if (room.counter < 0xB4) return;
  sound.rampSet(kMusicRamp, 0);
  stopSpeech(sound);
  playTrack(room, tracks, request, sound);
  room.counter = 0;
  room.trackState = 0;
}

// The DJ's states (1, 2 and 4 to 0x11): the pair, the name clip, the stings, the chatter.
void djStates(MusicRoom& room, const MusicRoomTracks& tracks, std::int32_t request, MusicRoomSound& sound) {
  switch (room.trackState) {
    case 1:
      if (room.counter < 0x78) return;
      room.trackPair = sound.startPair(kTrackPairFirst, kTrackPairSecond, kFullVolume, kFullVolume, kVoiceRamp);
      advanceKeep(room);
      return;
    case 2:
      if (sound.pairPlaying(room.trackPair)) return;
      panelFadeOut(room);
      sound.rampTo(kMusicRamp, sound.musicCeiling(), 0x78);
      advanceKeep(room);
      return;
    case 4: if (room.counter >= 0x78) startClip(room, rowOf(tracks, request).name + kNameClips, sound); return;
    case 6: if (room.counter >= 0x28) startClip(room, sound.random() % kStingCount + kStingClips, sound); return;
    case 8:
      if (room.counter < 10) return;
      room.trackState = 0xC;
      room.counter = 0;
      room.chatter = rowOf(tracks, request).chatter;
      return;
    case 9: startListClip(room, nextListA(room), sound); return;
    case 0xB: delay(room, 0x14); return;
    case 0xC: startListClip(room, nextListB(room), sound); return;
    case 0xE: chatterDone(room); return;
    case 0xF: startClip(room, sound.random() % kOutroCount + kOutroClips, sound); return;
    case 0x11: delay(room, 0x32); return;
    case 5: case 7: case 0xA: case 0xD: case 0x10: waitSpeech(room, sound); return;
    default: return;
  }
}

// 0x2A4360: one call in state 5. A request for another track stops what plays and starts it; else the counter runs and the chain's state steps. Returns the track playing, or the next one at the chain's end.
std::int32_t stepTrack(MusicRoom& room, const MusicRoomTracks& tracks, std::int32_t request, MusicRoomSound& sound) {
  if (room.track != request) {
    sound.rampSet(kMusicRamp, 0);
    stopSpeech(sound);
    playTrack(room, tracks, request, sound);
    return room.track;
  }
  if (room.counter < kCounterCap) room.counter += 1 + kLoadingFlag;
  switch (room.trackState) {
    case 0: trackReady(room, sound); break;
    case 3: trackPlays(room, tracks, request, sound); break;
    case 0x12: outroCue(room, sound); break;
    case 0x13:
      if (room.counter < 0xB4 || sound.playing()) break;
      ++room.trackState;
      return nextTrack(tracks, room.track);
    case 0x14: return nextTrack(tracks, room.track);
    case 99: restartTrack(room, tracks, request, sound); break;
    default: djStates(room, tracks, request, sound); break;
  }
  return room.track;
}

// ---- 0x2A4970: the outer state ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// State 3, once: the sound set up for the player (the reverb's depth, the stream channels, the clip buffer, the voices' level), the overlay on, the DJ's intro pair, the two lists shuffled.
void setUp(MusicRoom& room, MusicRoomSound& sound) {
  room.streamMode = kStreamModeRunning;
  sound.reverbDepth(0, 0, 0, -1);   // both reverb halves silent
  sound.reverbDepth(1, 0, 0, -1);
  if (!sound.clipBufferHeld()) sound.clipBufferTake(kClipPages, kClipKind);
  sound.streamsSetUp(kStreamsWord);
  room.fading = 1;
  room.shown = 1;
  panelFadeIn(room);
  sound.rampSet(kVoicesRamp, static_cast<std::int32_t>(static_cast<float>(sound.levelWord(1)) * kVoiceScale) & 0xFFFF);
  room.introPair = sound.startPair(kIntroFirst, kIntroSecond, kFullVolume, kFullVolume, kVoiceRamp);
  shuffle(room.listA, kListASize, sound);
  shuffle(room.listB, kListBSize, sound);
  ++room.state;
}

// State 6: the goodbye's end (the speech done and the music's fade over): the music stops, the voices end, the player's banks go; the answer -99.
std::int32_t leaving(MusicRoom& room, MusicRoomSound& sound) {
  if (sound.playing() || sound.rampLevel(kMusicRamp) != 0) return kAnswerLeaving;
  sound.musicStop();
  sound.streamWait();
  sound.stopVoices(0xFF);
  room.state = 0;
  sound.releaseBanks(4);
  return kAnswerLeft;
}

// State 8: 0x59 ticks after a change, a change cue.
void changeCue(MusicRoom& room, MusicRoomSound& sound) {
  if (++room.waitCounter <= kChangeCueAfter) return;
  sound.soundStart(room.cueCount % 3 + kChangeCueFirst, kFullVolume, kVoiceRamp);
  ++room.cueCount;
  room.waitCounter = 0;
  ++room.state;
}

std::int32_t stepRoomState(MusicRoom& room, const MusicRoomTracks& tracks, std::int32_t request, MusicRoomSound& sound) {
  switch (room.state) {
    case kStateSetUp:
      setUp(room, sound);
      [[fallthrough]];
    case kStateIntro:
      if (!sound.pairPlaying(room.introPair)) ++room.state;
      return room.track;
    case kStateTracks: return stepTrack(room, tracks, request, sound);
    case kStateLeaving: return leaving(room, sound);
    case kStateChanged:
      ++room.state;
      room.waitCounter = 0;
      return room.track;
    case kStateCueDelay:
      changeCue(room, sound);
      return room.track;
    case kStateCueWait:
      if (!sound.playing()) room.state = kStateTracks;
      return room.track;
    default: return kAnswerIdle;
  }
}

// 0x2A5C70's own state: the first call sets it running; after the answer -99 the next call puts the player away (the overlay off, the voices' level back) and answers -99 again.
// Returns true when the call goes on to the pad and the outer state, else sets `answer`.
bool topState(MusicRoom& room, MusicRoomSound& sound, std::int32_t& answer) {
  if (room.top == kTopRunning) return true;
  if (room.top == kTopAnswered) {
    room.top = kTopIdle;
    room.shown = 0;
    sound.rampSet(kVoicesRamp, sound.optionLevel(kVoicesRamp));
    room.streamMode = kStreamModeOff;
    room.track = -1;
    answer = kAnswerLeft;
    return false;
  }
  if (room.top != kTopIdle) {
    answer = kAnswerOn;
    return false;
  }
  room.top = kTopRunning;
  room.streamMode = kStreamModeRunning;
  room.panel = 1;
  return true;
}

// The arrows' flash when Left or Right is pressed.
void flashArrow(MusicRoom& room, std::size_t side) {
  room.arrow[side] = 0;
  room.arrowCount[side] = 3;
}

}  // namespace

std::array<std::uint32_t, kRoomWords> roomWords(const MusicRoom& room) {
  static_assert(offsetof(MusicRoom, request) == (kRoomWords - 1) * sizeof(std::uint32_t), "the struct holds the game's words in their order");
  std::array<std::uint32_t, kRoomWords> words{};
  std::memcpy(words.data(), &room, sizeof words);
  return words;
}

std::int32_t trackCount(const MusicRoomTracks& tracks) {
  if (tracks.countWord == 0xD) return 17;
  if (tracks.countWord == 0xE) return 18;
  return 14;
}

std::int32_t nextTrack(const MusicRoomTracks& tracks, std::int32_t track) { return track + 1 < trackCount(tracks) ? track + 1 : 0; }

std::int32_t previousTrack(const MusicRoomTracks& tracks, std::int32_t track) { return track - 1 < 0 ? trackCount(tracks) - 1 : track - 1; }

MusicRoom initialRoom(const kit::ext::exe::ExeReader& image) {
  std::array<std::uint32_t, kRoomWords> words{};
  for (std::size_t i = 0; i < kRoomWords; ++i) words[i] = image.word(kRoomFirstAddress + static_cast<std::uint32_t>(4 * i));
  MusicRoom room;
  std::memcpy(&room, words.data(), sizeof words);   // the struct holds the words in the game's order (`roomWords`)
  return room;
}

void prepareRoom(MusicRoom& room) {
  room.repeat = 0;
  room.state = kStateSetUp;
}

// 0x2A4D28.
void stepPanelFade(MusicRoom& room) {
  if (room.panelStep > 0) {
    if (room.panelFade == kPanelFull) {
      if (room.helpAlpha < kHelpFull) {
        ++room.helpAlpha;
        return;
      }
      room.panelStep = 0;
      return;
    }
    room.panelFade += room.panelStep;
    if (room.panelFade > kPanelFull - 1) {
      room.panelFade = kPanelFull;
      room.fading = 0;
    }
    return;
  }
  if (room.panelStep == 0) return;
  if (room.helpAlpha > 0) {
    --room.helpAlpha;
    return;
  }
  if (room.panelFade == 0) {
    room.panelStep = 0;
    return;
  }
  room.panelFade += room.panelStep;
  if (room.panelFade < 1) {
    room.panelFade = 0;
    room.fading = 0;
  }
}

void stepAfterDrawing(MusicRoom& room) {
  if (room.shown == 0) return;
  if (room.panel != 0 && room.track >= 0) {
    for (std::size_t side = 0; side < 2; ++side) {   // the end of 0x2A5338
      const std::int32_t count = room.arrowCount[side];
      if (room.arrow[side] == 0 && count <= 0) continue;
      room.arrow[side] += count;
      room.arrowCount[side] = count - 1;
      if (room.arrow[side] == 0) room.arrowCount[side] = 0;
    }
  }
  ++room.grid;   // the end of 0x2A4BB0
}

std::int32_t stepMusicRoom(MusicRoom& room, std::uint16_t pad, const MusicRoomTracks& tracks, MusicRoomSound& sound) {
  std::int32_t answer = kAnswerOn;
  if (!topState(room, sound, answer)) return answer;
  if ((pad & kPadCircle) != 0 && room.state > 2) leave(room, sound);
  if ((pad & kPadStart) != 0) room.repeat = room.repeat == 0 ? 1 : 0;
  if ((pad & kPadUpDown) != 0) room.panel = room.panel == 0 ? 1 : 0;
  const std::int32_t stepped = stepRoomState(room, tracks, room.request, sound);
  if (stepped < 0) {
    if (stepped == kAnswerLeft) {
      room.top = kTopAnswered;
      return kAnswerLeaving;
    }
    return stepped == kAnswerLeaving ? kAnswerLeaving : kAnswerIdle;
  }
  room.request = stepped;
  if ((pad & kPadLeft) != 0) {
    const std::int32_t track = changeTrack(room, tracks, true, sound);
    if (track >= 0) room.request = track;
    flashArrow(room, 0);
  }
  if ((pad & kPadRight) != 0) {
    const std::int32_t track = changeTrack(room, tracks, false, sound);
    if (track >= 0) room.request = track;
    flashArrow(room, 1);
  }
  return kAnswerOn;
}

}  // namespace kamata::ui::menu::music_room
