#pragma once
// Contract K3 of K8 (docs/K8_PLAN.md 3.2): what a menu screen asks of the rest of the program that is not drawing: the game's sound calls and the library's random draws, each made at the point of the original's
// call and carrying that call's site (the address it returns to). A screen never knows what the services do; `host` implements them over the sound state and the shared random stream, the menus' test module
// records them. Only added to after this piece.
#include <cstdint>
#include <span>

namespace kamata::ui::menu {

// The address of the original call's return, a constant the ported code passes (the trace's `ra`).
using Site = std::uint32_t;

// The sound functions the menu trace logs (kind 'S'), the value being the function's address in the game. A screen calls `sound` with the function and the arguments that mean something; the result is what the
// call returns (the queries), zero for the others.
enum class SoundFn : std::uint32_t {
  VoiceRequest = 0x2963F0,   // a voice request (the cue's second half)
  Cue = 0x2A0440,            // 0x2A0440(cue, 0xFFFF, 3): a menu cue by number
  Fn2A01F0 = 0x2A01F0,
  Fn2A02E0 = 0x2A02E0,
  BankRelease = 0x2A0368,    // release one sound bank
  Fn2A0460 = 0x2A0460,
  SoundStart = 0x2A0A50,     // 0x2A0A50(sound id, 0xFFFF, ramp): starts, queues or turns a sound into a channel request (the same function the race's voices use)
  Fn2A0558 = 0x2A0558,
  Fn2A06B8 = 0x2A06B8,
  Fn2A07C8 = 0x2A07C8,
  Playing = 0x2A0818,        // 0x2A0818(): 1 while the last cue is still playing (K8 K5: logged by the traces since k8-w7-d; the turntable's second cue waits on it)
  Fn2A0898 = 0x2A0898,
  Fn2A0E48 = 0x2A0E48,
  Fn2A0F30 = 0x2A0F30,
  Fn2A0F88 = 0x2A0F88,
  MusicQuery = 0x2A1008,     // the current track (the screens ask "is it already track N")
  Fn2A1010 = 0x2A1010,
  MusicStart = 0x2A1118,     // (track, 0)
  MusicPair = 0x2A12F0,      // switch the 3 and 5 channels' stereo pair
  Fn2A1340 = 0x2A1340,
  MusicReady = 0x2A1340,     // the same function: 1 when the started track is ready (a host answers 1 when it is playing; the opening waits on it)
  MusicGo = 0x2A1360,        // "go": a paused music runs (not a stop; docs/status/k8/a1.md 1.1)
  MusicStop = 0x2A13A0,      // stop: the current track becomes -1
  // K8 U4 (additive): the sound driver's two option calls, which the oracle logs as kind V (the test module takes those records for sound calls where a row does not name them as helpers).
  OptionLevel = 0x2993E0,    // (ramp, step): the options' setting of ramp 0 (effects), 1 (voice) or 2 (music) and the ramp's level from its table
  OptionStereo = 0x2993C8,   // (stereo): the stereo word, 0 mono
  // The music player (additive; docs/status/k8/music-player.md). Ramps, the pair's query, the reverb depth, the voices' stop, the bank set's release, the clip buffer.
  RampTo = 0x294D40,          // (ramp, target, frames)
  RampSet = 0x294D20,         // (ramp, level)
  RampLevel = 0x294E68,       // (ramp): the ramp's level now
  RampOptionLevel = 0x299388, // (ramp): the level the options give the ramp
  PairPlaying = 0x2A0580,     // (): the voice pair's first sound plays
  ReverbDepth = 0x295C58,     // (half, first, second, mode)
  StopVoices = 0x298C38,      // (mask)
  BankSetRelease = 0x29FE60,  // (set): the banks loaded under the set go
  ClipBuffer = 0x2A0F20,      // (): whether the clip buffer is held
  // Two reads of the sound driver's level table the player makes (not functions: the value is the address of the word read): the table `0x1E37468` (ramp, step) and its bases `0x1E36780` (ramp), which are step 12.
  RampTableLevel = 0x1E37468,
  RampBase = 0x1E36780,
};

// The loader's and the streaming's calls the menus poll (K3, added by K8 piece K3; D1340). The value is the function's address in the game. A menu asks and goes on in the same tick: whether what it waits for is done
// is the services' answer, so how long a wait lasts is the host's (the loader's real progress) and the walk's recorded length in the test module.
enum class LoaderFn : std::uint32_t {
  ResourceLoad = 0x274120,   // (first entry, count, heap): 0 not started or busy, 2 started, 1 done (the game's own answer)
  FileLoad = 0x2937C0,       // (out, file, address): a file read the screen polls once a tick; done when the answer is 1
  StreamWait = 0x29A508,     // the stream wait the screens start (`0x29A630`, `0x29A670`)
  JobsWait = 0x298F28,       // the library's job wait
  LoadDone = 0x294460,       // the loader's done query
  BankLoad = 0x2A00D8,       // (entry, 3, 0): a voice bank's load, polled until done (kit/ext/results_bank `voiceLoadStep`)
  ModelLoad = 0x274240,      // K8 U5 (additive): a car model's load (model, -1, -1) or one of a car's nine paints (model, index % 3, index / 3): answers how many it has made; the logged fourth word is the index
  RaceLoad = 0x217678,       // (): the race's loader, run once a tick by the music player's hand-off (state 3) until it answers done (1); the hub's mode (`0x1DBFCE0` = 8) tells it what to load
  CardBusy = 0x297FE0,       // (): 1 while the memory card's driver is busy, 0 when it is ready (the opposite of the loads); the default answers 0, since a host has no card traffic of its own
  MenusLoad = 0x24C838,      // (mode): the menus' own resource loader, run once a tick by the Grand Prix runner's leave (state 0x11) until it answers done; after the ending it reloads what entry 900 overwrote (K8 ending)
};

class MenuServices {
 public:
  virtual ~MenuServices() = default;
  virtual std::int32_t sound(Site site, SoundFn fn, std::span<const std::int32_t> args) = 0;
  // One draw of the library's `rand`, at `site`.
  virtual std::uint32_t random(Site site) = 0;
  // A poll of the loader at `site`: 1 when what the menu waits for is done, 0 while it is not, and for `ResourceLoad` the game's own 0, 1 or 2. The default says done at once, for a host that loads in one step; `CardBusy` is the one query that answers 1 for "not done", so its default is 0 (ready).
  virtual std::int32_t loader(Site site, LoaderFn fn, std::span<const std::int32_t> args) {
    (void)site;
    (void)args;
    return fn == LoaderFn::CardBusy ? 0 : 1;
  }
};

}  // namespace kamata::ui::menu
