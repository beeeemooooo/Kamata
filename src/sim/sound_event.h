#pragma once
// What the game's sound code hands to its driver, said by meaning (K4_PLAN decisions 2 and 5; docs/behaviour/fields-sound.md 14 to 17). Two sources append them: the
// update tree's requests for a streamed channel and the streams' own callbacks and starts (the last six events) and the flush that runs at the start of every tick (`stepSoundFlush`, sound_flush_stage.h), which
// says what the voices, the reverb and the master volume are to be. Nothing here is the driver's encoding: no command number, no mask word, no record layout, no core.
// A consumer (the host's sound adapter, the V4 translator of the tests) maps them.
#include <cstdint>
#include <variant>

#include "core/sample_ref.h"
#include "core/sound_envelope.h"

namespace kamata::sim {

// Which fields of a voice a `VoiceChange` sets.
struct VoiceFields {
  bool left = false;      // the level of the left side
  bool right = false;     // the level of the right side
  bool note = false;      // the note the voice plays, fine tune in 1/128 semitone
  bool baseNote = false;  // the note at which the sample plays at its own rate
  bool sample = false;
  bool attackDecay = false;      // the envelope's attack, decay and sustain level (the game's first envelope word)
  bool sustainRelease = false;   // the envelope's sustain course and release (the game's second envelope word)
  friend bool operator==(const VoiceFields&, const VoiceFields&) = default;
};

// A voice's fields changed: `fields` says which, and only those members hold values (the others are zero). A voice that starts gets all seven, with a `VoiceKey` on after.
struct VoiceChange {
  std::int32_t voice;
  VoiceFields fields;
  std::int16_t left, right;
  std::uint16_t note, baseNote;
  core::SampleRef sample;
  core::SoundEnvelope envelope;  // only the halves `fields` names hold values (core::withHalvesOf)
};

// A voice is keyed on (it starts at the fields it has) or off (it is released).
struct VoiceKey {
  std::int32_t voice;
  bool on;
};

// A voice's reverb is switched on or off.
struct VoiceReverb {
  std::int32_t voice;
  bool on;
};

// The reverb of a half of the voices (`half` 0 for voices 0 to 23, 1 for 24 to 47) is set to a mode, with its delay and feedback.
struct ReverbMode {
  std::int32_t half;
  std::int32_t mode, delay, feedback;
};

// The depth of a half's reverb, as the flush has moved it toward its target.
struct ReverbDepth {
  std::int32_t half;
  std::int16_t left, right;
};

// The master volume of a half; `fields` as `SoundCommon::fields` (1 left, 2 right, 0x1000 the attributes the game sets with them).
struct MasterVolume {
  std::int32_t half;
  std::uint32_t fields;
  std::int16_t left, right;
};

// A streamed slot (docs/behaviour/streams.md; `slot` 0 and 1 are the music's pair, 2 the announcer's) is made to play a clip of the table of sounds: `clip` is the entry's first word, the
// number of the clip's place in `SoundData::clips` (D619), and `pages` its length in pages of 256 bytes. (A state read from an image, as V1 and V4 do, carries the original's address in
// the entry's first word and so here; nothing but those checks reads it, and they compare it as the opaque place it is.)
struct StreamClip {
  std::uint32_t slot;
  std::uint32_t clip;
  std::uint32_t pages;
};

// A streamed slot is made to play a clip the game keeps in its own memory (0x2986F0, asked with the ids from 0x1F4F): `place` is where the original's memory holds it and `blocks` its
// length in blocks of 0x800 bytes. This program has no such memory and reads no such clip (the loader makes no entries for these ids: the entries of the demo's race, the only one that
// asks, are all zero), so the host has nothing to play and lets the slot's voice run silent; the event says that the game asked.
struct StreamMemoryClip {
  std::uint32_t slot;
  std::uint32_t place;
  std::uint32_t blocks;
};

// A streamed slot goes silent: the game stopped it, or its clip ran out.
struct StreamStop {
  std::uint32_t slot;
};

// The music: the pair of slots 0 and 1 (the left and right channel) plays the stream of archive entry `entry`, which has `channels` interleaved channels, from its first sector and again
// from it when it ends; `running` false starts it paused (the game tells it to go with `StreamDiscRun`). The levels of the two voices (47 and 46) come with the voices' own events.
struct StreamDiscStart {
  std::uint32_t entry;
  std::uint32_t channels;
  bool running;
};

// The paused music goes (0x298348 with 1: a stream started with the flag, told to run).
struct StreamDiscRun {};

// The music pair plays channels `2 * pair` and `2 * pair + 1` of a four-channel stream (0x2982B0).
struct StreamDiscPair {
  std::uint32_t pair;
};

// The music is stopped: both slots go silent (0x2981D8).
struct StreamDiscStop {};

using SoundEvent = std::variant<VoiceChange, VoiceKey, VoiceReverb, ReverbMode, ReverbDepth, MasterVolume, StreamClip, StreamMemoryClip, StreamStop, StreamDiscStart, StreamDiscRun, StreamDiscPair, StreamDiscStop>;

}  // namespace kamata::sim
