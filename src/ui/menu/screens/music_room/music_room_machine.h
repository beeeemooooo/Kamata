#pragma once
// The music player's machine (docs/behaviour/menus/music_player_room.md 2): what the demo handler in its preview mode (`0x20005`) asks of `0x2A5C70` once a tick, without the drawing: the pad's Circle, Start,
// Up/Down, Left and Right, the outer state (`0x2A4970`: the DJ's intro, the tracks, the goodbye), the track's chain (`0x2A4360`: the stream, the DJ's pair, the duration, the clips and the chatter, the next track),
// and the overlay's own state steps that its drawing makes (the panel's fade `0x2A4D28`, the arrows' bounce at the end of `0x2A5338`, the backdrop's counter at the end of `0x2A4BB0`). Pure: the words are a plain
// struct (`MusicRoom`, the game's globals in their order), the sound and the library's `rand` are an interface (`MusicRoomSound`, one function per game function), the track table is data the caller reads from
// the executable (`MusicRoomTracks`). Ported from the decompile (Ghidra, `0x2A4030` to `0x2A5C70`); proved against the oracle's words and sound calls (tests/menu/music_room_trace_test.cpp).
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/menu_pads.h"

namespace kamata::ui::menu::music_room {

// The player's words, in the game's order from `0x3343E8` (gp - 0x6288) to `0x33445C`, then the shuffled lists, the track's pair handle and the stream word. Names are Kamata's; the addresses are the game's.
// They are the game's globals: made once from the executable's initial data (`initialRoom` reads the 30 words; a plain `MusicRoom{}` is all zero, not the game's first visit) and kept from one visit to the next
// (only the preview's load resets what `0x2A4858` resets: `prepareRoom`).
struct MusicRoom {
  std::int32_t state = 0;         // 0x3343E8: 0x2A4970's state: 3 the set-up, 4 the DJ's intro, 5 the tracks, 6 leaving, 7 to 9 after a change (0 to 2: the preview's load, 0x2A4858)
  std::int32_t track = 0;         // 0x3343EC: the track playing (-1 none)
  std::int32_t panel = 0;         // 0x3343F0: the panel's lines and arrows shown (Up or Down toggles it)
  std::int32_t cueCount = 0;      // 0x3343F4: counts the cues `0x39 + n % 3`
  std::int32_t bankStep = 0;      // 0x3343F8: the bank loads' step (0x2A3E98)
  std::int32_t parsing = 0;       // 0x3343FC: the package's parse (0x2A3F70)
  std::int32_t listAIndex = 0;    // 0x334400
  std::int32_t listBIndex = 0;    // 0x334404
  std::int32_t trackState = 0;    // 0x334408: 0x2A4360's state
  std::int32_t repeat = 0;        // 0x33440C: Start toggles it
  std::uint32_t counter = 0;      // 0x334410: ticks in the track's state (one more a call, plus the loading flag)
  std::int32_t chatter = 0;       // 0x334414: the chatter clips left
  std::int32_t fading = 0;        // 0x334418: the panel's fade runs (its colours take the fade's alpha)
  std::int32_t shown = 0;         // 0x33441C: the overlay is drawn
  std::int32_t helpAlpha = 0;     // 0x334420: the help lines' alpha step, 0 to 0xF
  std::int32_t panelFade = 0;     // 0x334424: the panel's fade, 0 to 0x3C
  std::int32_t panelStep = 0;     // 0x334428: the fade's direction (1 in, -1 out, 0 still)
  std::int32_t loadStep = 0;      // 0x33442C: 0x2A4858's own step (the music's fade before the banks)
  std::int32_t introPair = 0;     // 0x334430: the DJ's intro pair's handle
  std::int32_t waitCounter = 0;   // 0x334434: the states 7 and 8's counter
  std::uint32_t grid = 0;         // 0x334438: the backdrop's counter (its sprites flicker by bits 1 and 2)
  std::uint32_t unused43C = 0;    // 0x33443C
  std::uint32_t nameFormat = 0;   // 0x334440: the title's format, "\"%s\"" in the executable's data (not a word the code writes)
  std::uint32_t unused444 = 0;    // 0x334444
  std::array<std::int32_t, 2> arrow{};        // 0x334448, 0x33444C: the left and right arrows' growth
  std::array<std::int32_t, 2> arrowCount{};   // 0x334450, 0x334454: their bounce's step
  std::int32_t top = 0;           // 0x334458: 0x2A5C70's own state: 0, 10 running, 0x14 the answer given
  std::int32_t request = 0;       // 0x33445C: the track asked for
  std::array<std::uint8_t, 16> listA{};   // 0x1DA9130: 14 clips' order (shuffled at the set-up)
  std::array<std::uint8_t, 16> listB{};   // 0x1DA9140: 15
  std::int32_t trackPair = 0;     // 0x334C9C: the track's DJ pair's handle
  std::int32_t streamMode = 0xFF; // 0x1E37440: 3 while the player runs, 0xFF after
};

// The words from `state` to `request` (0x3343E8 to 0x33445C): 30 words.
inline constexpr std::size_t kRoomWords = 30;
inline constexpr std::uint32_t kRoomFirstAddress = 0x3343E8;
std::array<std::uint32_t, kRoomWords> roomWords(const MusicRoom& room);

// One row of the track table `0x312508 + n * 0x14`.
struct MusicTrack {
  std::int32_t stream = 0;     // the music stream's id (0x2A1118)
  std::int32_t name = 0;       // the name clip's index (`0x1F4F + name`)
  std::int32_t duration = 0;   // ticks before the DJ's outro
  std::int32_t chatter = 0;    // chatter clips after it
  std::int32_t kind = 0;       // the fifth word (not read by the machine)
};
inline constexpr std::size_t kMaxTracks = 18;
inline constexpr std::uint32_t kTrackTable = 0x312508, kTrackStride = 0x14;
struct MusicRoomTracks {
  std::array<MusicTrack, kMaxTracks> rows{};
  std::int32_t countWord = 0;   // the career record's word 0x1E2F47C (+0x237C): 0xD 17 tracks, 0xE 18, else 14
};
std::int32_t trackCount(const MusicRoomTracks& tracks);
std::int32_t nextTrack(const MusicRoomTracks& tracks, std::int32_t track);       // 0x2A42B0
std::int32_t previousTrack(const MusicRoomTracks& tracks, std::int32_t track);   // 0x2A42E8

// The game's functions the machine calls, by address. The queries answer as the game's do; the others are calls.
class MusicRoomSound {
 public:
  virtual ~MusicRoomSound() = default;
  virtual void rampTo(std::int32_t ramp, std::int32_t target, std::int32_t frames) = 0;   // 0x294D40
  virtual void rampSet(std::int32_t ramp, std::int32_t level) = 0;                        // 0x294D20
  virtual std::int32_t rampLevel(std::int32_t ramp) = 0;                                  // 0x294E68: the ramp's level now
  virtual std::int32_t optionLevel(std::int32_t ramp) = 0;                                // 0x299388: the ramp's level at its option setting
  virtual std::int32_t levelWord(std::int32_t index) = 0;                                 // the sound driver's words 0x1E36780 (0) and 0x1E36784 (1)
  virtual std::int32_t musicCeiling() = 0;                                                // 0x1E37524: ramp 2's level table, entry 15
  virtual std::int32_t startPair(std::int32_t first, std::int32_t second, std::int32_t volume, std::int32_t secondVolume, std::int32_t ramp) = 0;   // 0x2A0460: the second voice's handle
  virtual bool pairPlaying(std::int32_t handle) = 0;                                      // 0x2A0580: the voice pair's first sound still plays (`handle` is the game's argument, which the function ignores)
  virtual void stopPair() = 0;                                                            // 0x2A0558
  virtual void stopGameSound() = 0;                                                       // 0x2A0898
  virtual bool playing() = 0;                                                             // 0x2A0818
  virtual void soundStart(std::int32_t id, std::int32_t volume, std::int32_t ramp) = 0;   // 0x2A0A50
  virtual void musicStart(std::int32_t stream, bool paused) = 0;                          // 0x2A1118
  virtual bool musicReady() = 0;                                                          // 0x2A1340
  virtual void musicGo() = 0;                                                             // 0x2A1360
  virtual void musicStop() = 0;                                                           // 0x2A13A0
  virtual bool clipBufferHeld() = 0;                                                      // 0x2A0F20
  virtual void clipBufferTake(std::int32_t pages, std::int32_t kind) = 0;                 // 0x2A0F88
  virtual void streamsSetUp(std::int32_t word) = 0;                                       // 0x2A0E48
  virtual void reverbDepth(std::int32_t half, std::int32_t first, std::int32_t second, std::int32_t mode) = 0;   // 0x295C58: a reverb half's depth (`SoundFn::ReverbDepth`)
  virtual void streamWait() = 0;                                                          // 0x29A508
  virtual void stopVoices(std::int32_t mask) = 0;                                         // 0x298C38
  virtual void releaseBanks(std::int32_t set) = 0;                                        // 0x29FE60
  virtual std::int32_t random() = 0;                                                      // the library's rand (0x2D5F40)
};

// The pad's edge bits the machine reads (`0x3683A0`, port 0's pressed word): Circle and Start here, the directions the menus' (kit/menu_pads.h).
inline constexpr std::uint16_t kPadCircle = 0x20, kPadStart = 0x800;
using menu::kPadLeft;
using menu::kPadRight;
inline constexpr std::uint16_t kPadUpDown = static_cast<std::uint16_t>(menu::kPadUp | menu::kPadDown);

// The answers of `stepMusicRoom`, the game's return values: 1 on, -1 nothing to do, -98 leaving, -99 left (the demo's fade out starts).
inline constexpr std::int32_t kAnswerOn = 1, kAnswerIdle = -1, kAnswerLeaving = -98, kAnswerLeft = -99;

// The words as the executable's data has them (the first visit's): the 30 words from `kRoomFirstAddress`; the lists, the pair's handle and the stream word are the boot's (zero, zero, 0xFF).
MusicRoom initialRoom(const kit::ext::exe::ExeReader& image);
// What the preview's load (`0x2A4858`, its first step) leaves: repeat off; and at its end the state 3 (the set-up runs at the machine's first call).
void prepareRoom(MusicRoom& room);

// The panel's fade (`0x2A4D28`), the first thing `0x2A59E8` does each tick: the drawing reads the words it leaves.
void stepPanelFade(MusicRoom& room);
// What the drawing steps after it has drawn (only while the overlay is shown): the arrows' bounce (`0x2A5338`, while the panel and a track are shown) and the backdrop's counter (`0x2A4BB0`).
void stepAfterDrawing(MusicRoom& room);
// The rest of `0x2A5C70`, after the drawing: the pad's edge `pad`, the outer state and the track's chain. Returns the game's answer.
std::int32_t stepMusicRoom(MusicRoom& room, std::uint16_t pad, const MusicRoomTracks& tracks, MusicRoomSound& sound);

}  // namespace kamata::ui::menu::music_room
