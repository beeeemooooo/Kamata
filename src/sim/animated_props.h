#pragma once
// The animated props' textures: which picture each of the two patches shows (D65, D170; docs/formats/COURSE_MODEL.md 9). The original's `0x221770`, which the draw `0x221898` runs after the props' draw every tick
// (unless the course group is 6), sends one chain of the props file for each patch into the graphics chip's memory, over the course's own texels:
//
//   - the SMALL patch (28 x 12 texels of the atlas at block 0x33A0, a 16-entry palette at 0x37EF): chain `p[0]` (the default) or the animation's frame `p[1 + ((c >> 3) & 7)]`, one of eight, changing every 8 ticks;
//   - the BIG patch (96 x 64 texels of the atlas at 0x2FA0, a palette at 0x380D): chain `p[9]` (the default) or `p[10 + t]`, one picture for each of the 14 race tracks.
//
// `c` is the counter 0x334AC0 (`StartSignal::counter`: the ticks `0x221528` has run since the course's load) and `t` the word 0x1DC0B74, world +0xA44, which is `Race::trackChoice`: the race's MUSIC track, the
// copy `0x213D58` makes of the menu's choice (0x1DC0040), -1 for none. It is not "the car the view follows" (D65 and D170 assumed so; the code reads the word of the music track, and `0x213D58` and the pause menu's
// resume are the only writers). Both inputs are a function of the tick and the race's choice, so the picture is a pure function of facts and nothing is written during a race (D55's condition).
//
// The game's rule, read from the instructions at `0x221770` (not the doc's earlier summary): when `t >= 14` (signed: a negative `t` is below 14) nothing is sent at all and the patches keep whatever was sent
// last; otherwise, with the mode word of the hub (`0x1DBFCE0`, `Race::raceMode`) in 0 to 2 or 4 to 6 (so not the free run's 3, not 7 and above, not negative), the silence word (`0x1DC0BD8`, `Race::silence`) zero and
// `t >= 0`, the two animated chains are sent; in every other case the defaults. Kamata has no history of what was sent last: `t >= 14` (no race has such a track: the menu's tracks are 0 to 13) shows the defaults.
#include <cstdint>

namespace kamata::sim {

inline constexpr std::int32_t kAnimatedSmallFrames = 8;     // the small patch's frames, chains `p[1]` to `p[8]` (`p[0]`, the default, is chain 0 of the patch's group)
inline constexpr std::int32_t kAnimatedBigPictures = 14;    // the big patch's pictures, chains `p[10]` to `p[23]` (`p[9]`, the default, is chain 0 of its group)
inline constexpr std::int32_t kAnimatedFrameTickShift = 3;                       // a small frame is the counter shifted right by this (the original's `sra`)
inline constexpr std::int32_t kAnimatedFrameTicks = 1 << kAnimatedFrameTickShift;   // the ticks a small frame lasts

// What `0x221770` makes the two patches show: the index of the chain in the patch's own group, 0 the default.
struct AnimatedPropsChoice {
  std::int32_t smallFrame = 0;    // 0 the default (`p[0]`), 1 to 8 the frame `p[smallFrame]`
  std::int32_t bigPicture = 0;    // 0 the default (`p[9]`), 1 to 14 the track's picture `p[9 + bigPicture]`, bigPicture = trackChoice + 1
  bool operator==(const AnimatedPropsChoice&) const = default;
};

// The choice `0x221770` makes at the draw of a tick whose counter (after `0x221528`'s add) is `counter`. Pure.
constexpr AnimatedPropsChoice animatedPropsChoice(std::int32_t raceModeWord, std::int32_t silence, std::int32_t trackChoice, std::int32_t counter) {
  const bool inRace = (raceModeWord >= 0 && raceModeWord <= 2) || (raceModeWord >= 4 && raceModeWord <= 6);
  if (!inRace || silence != 0 || trackChoice < 0 || trackChoice >= kAnimatedBigPictures) return {};
  const std::int32_t rounded = counter >= 0 ? counter : counter + 7;   // the original's `movn` and arithmetic shift: the frame is bits 3 to 5 of the counter
  const std::int32_t frame = (rounded >> kAnimatedFrameTickShift) & (kAnimatedSmallFrames - 1);
  return {1 + frame, 1 + trackChoice};
}

// WHICH TICK'S choice a tick's draws read, measured (2026-11-25): the oracle's GS stream of r4 (fields 3985 to 4012, `animprops-b`) holds the upload of the 28 x 12 patch at the start of every field, ahead
// of the draws that read it, and it changes picture in the field of the tick whose counter is a multiple of 8 (the field label is the tick + 2517: BASELINES K3b B4, `course-lamps.md` 5): a tick's draws read the choice of
// that tick's own counter, not the tick before's, whatever the order of the calls in `0x218968` looks like. Kamata's shot of the tick with the counter's own choice has the oracle's icon pixels at a mean error of 0.86
// (0.75 at the next boundary); with the choice of counter - 1 it has 27.5 (19.6). So `view::PropFacts` carries `animatedPropsChoice` of the tick's counter, in every view.

}  // namespace kamata::sim
