#pragma once
// The sound of the screens before the race (register D886, docs/behaviour/cinematic.md 2.1): the opening cinematic's music. The screen's three stream events arrive as cues (`CinematicMusic`, the one file
// that reads the screen's own type); this object turns them into the events the game's calls make (`0x2A1118(1, 1)` is a paused `StreamDiscStart` of archive entry 0 with the music's levels, `0x2A1360` a
// `StreamDiscRun`, `0x2A13A0` a `StreamDiscStop`), and each screen tick renders one block of samples from them, through the same adapter and mixer the race's sound uses (a `RaceSound` of its own over
// the stream's bytes, loaded with the flow). The blocks go to the ring the run's one device reads (`borrowOutput`: the race's ring, made when the device is opened); the race's sound writes the
// same ring from its first tick, and the screens write none after it, so the hand-over is the change of writer and nothing is opened again. Stepped on the tick loop's thread, once for each screen tick,
// even when no event came (the ring would otherwise run dry), so a run's blocks do not depend on the device. It includes `sim` (the events) and `race_sound`; no audio header and no view header.
#include <cstdint>
#include <string>
#include <vector>

#include "host/audio_ring.h"
#include "host/music_levels.h"
#include "host/race_sound.h"
#include "host/sound_assets.h"
#include "host/sound_wants.h"
#include "sim/sound_event.h"

namespace kamata::sim {
struct SoundData;
}

namespace kamata::host {

// The cinematic's music is stream id 1 of the game's table, archive entry 0 (the stream of id `n` is entry `n - 1`, streams.md 4), two channels (`0x2A1118`: four only for the ids 3 and 5).
inline constexpr std::uint32_t kCinematicMusicEntry = 0;
inline constexpr std::uint32_t kCinematicMusicChannels = 2;

// What the flow loads for its music: the archive entry of the cinematic's stream (the screens' music in general is K8's).
SoundWants flowMusicWants();

// The levels `0x2A1010` gives a music of stream id 1 with the loaded options: the options' level of the id, scaled, through the voice's levels (`0x294038`, given pan, locked, the stream's ramp 2 at its
// level, the options' stereo word). The ramp is assumed at its level, as the sound's reset leaves it before the race's set-up changes it (docs/behaviour/streams.md 9).
MusicLevels cinematicMusicLevels(const sim::SoundData& data);

// What the screen asks of the music: `0x2A1118(1, 1)`, `0x2A1360` and `0x2A13A0`/`0x29A670`.
enum class MusicCue : std::uint8_t { Prepare, Start, Stop };

// One cue the screen gave, with the flow tick (the screens' ticks so far, the sound's own count) it came in.
struct MusicMark {
  std::uint64_t tick = 0;
  MusicCue cue = MusicCue::Prepare;
};

// One level word the music gave a voice (the voice 47's left or the voice 46's right), with the screen tick whose block it is for.
struct MusicLevelWord {
  std::uint64_t tick = 0;
  std::int32_t voice = 0;
  std::int16_t level = 0;
};

class FlowMusic {
 public:
  FlowMusic(SoundAssets assets, MusicLevels levels);

  // Writes each block to `ring`, which outlives this object.
  void borrowOutput(AudioRing& ring) { sound_.borrowOutput(ring); }

  // Queues the events of `cue` for the next block.
  void cue(MusicCue cue);

  // One screen tick: renders its block from the events `cue` was given since the last tick.
  void step();

  const std::vector<MusicMark>& marks() const { return marks_; }

  // Every level word given to the voices, in order (what V4 compares with the oracle's flush words).
  const std::vector<MusicLevelWord>& levelWords() const { return words_; }

  // The events of the run, each with its tick, and the mixer's counts: the lines a run prints.
  std::string summary() const;

 private:
  void giveLevels(std::int16_t left, std::int16_t right);

  RaceSound sound_;
  MusicLevels levels_;
  std::uint16_t given_ = 0;   // the voices' given level, which the flush moves toward `levels_.target` from the go on
  bool running_ = false;
  sim::Events pending_;
  std::vector<MusicMark> marks_;
  std::vector<MusicLevelWord> words_;
};

}  // namespace kamata::host
