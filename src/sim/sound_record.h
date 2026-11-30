#pragma once
// The records of the game's sound allocator (docs/behaviour/fields-sound.md 1): the fields of the original's records that the update tree
// touches, with the names of that table. Where each sits in the game's memory is the field map in tests/v1/thunks/sound_map.h (the loader and
// the thunks know it; `src` does not). Plain values, copied with `=`. A handle is a word the caller keeps; the voice that holds it names it as
// its owner by a reference (`HandleRef`), a guest address in the thunks and an index once the loader turns it into one (simstate.md 3.3).
#include <array>
#include <cstdint>

#include "core/sample_ref.h"
#include "core/sound_envelope.h"

namespace kamata::sim {

// A reference to a request slot of the game's queue: 0 for none.
using SlotRef = std::uint32_t;

// A reference to a handle word: 0 for none, otherwise whatever names the word to the code that owns the handles (the stages never look inside). In the state
// (sound_state.h): 1 to 48 the handle of the voice of that number less one (the word a voice's owner names, which names the voice back: both directions agree,
// fields-sound.md 2), `kGameHandleRef` the game's own handle (the one its requests are made with).
using HandleRef = std::uint32_t;
inline constexpr HandleRef kGameHandleRef = 49;

// A handle word (sound_voice.h: bit 0 holds a voice, bit 1 it plays, bits 2 to 7 which voice, bits 8 to 19 the group).
struct SoundHandle {
  std::uint32_t word;
};

// A voice of the allocator (48 of them).
struct SoundVoice {
  std::uint32_t updateBits;    // the fields changed since the last flush, as the game numbers them (`kUpdate...`, sound_flush.h): a release clears them, the levels set bits 0 and 1, a new sound sets 0x600E3
  std::int16_t left, right;    // the levels the mixer plays the voice at
  std::uint16_t pitch;         // the voice's note, fine tune in 1/128 semitone (fields-sound.md 14)
  std::uint16_t baseNote;      // the note at which the sample plays at its own rate; copied from the group
  core::SampleRef sample;      // the sample (the V1 loader keeps the game's address in these four bytes until Q2: D614)
  std::int32_t key;            // the key asked at the next flush: 1 on, 2 off, 0 none; the flush clears it
  std::int32_t slot;           // -1: not in use; 1 its levels were set; 0 nothing since the last flush
  HandleRef owner;             // the handle that holds the voice, 0 none
  std::uint32_t silentTicks;   // the flush's count of ticks the voice has been silent while owned or in the wrong state; a new sound sets 0
  std::int16_t group;
  std::uint16_t pan;
  std::uint16_t targetVolume;   // what 0x296DA0 and a new sound store (the role is open)
  std::uint16_t volume;
  std::uint16_t targetLeft, targetRight;  // what 0x296D30 stores (the roles are open)
  std::uint16_t givenLeft, givenRight;  // the levels a voice of pan mode 1 takes
  core::SoundEnvelope envelope;  // copied from the group: the tone's loudness envelope, by meaning (nine bytes, so the bytes after it are single ones)
  std::uint8_t panMode;
  std::uint8_t flag;
  std::uint8_t ramp;           // the ramp number
  std::uint8_t locked;         // a locked voice is not released
  std::array<std::uint8_t, 3> tailPadding{};  // not a field: the bytes the alignment of the record would leave unnamed, so that a copy, a comparison and a hash see them
};

// A word of the allocator's state table, one for each voice (8 bytes in the game; the first word is the one the tree uses).
struct VoiceStateWord {
  std::int32_t word;           // what the mixer last said of the voice, or what the flush last asked of it: 0 silent, 1 on, 2 ended or keyed off, 3 on and ended
  std::int32_t age;            // ticks since the flush set `word` itself (1 or 2); from 2 on the next flush takes `word` from the mixer's report
};

// A ramp of the sound levels (16 of them, `kSoundRampCount`).
struct SoundRamp {
  std::uint16_t current;
  std::uint8_t mutes;          // a new sound on this ramp starts muted
  std::uint8_t active;
  std::uint16_t counter;
  std::int16_t step;
  std::uint16_t target;
};

// A sound group (the sound bank's record of a kind of sound; read by the tree, never written).
struct alignas(4) SoundGroup {  // word-aligned and a whole number of words: the table is copied and hashed by its bytes
  std::uint8_t priority;
  std::uint8_t kind;           // which voices may serve: 0 all, 1 the first half, 2 the last half
  std::uint8_t startKind;      // 1: the voice's reverb is switched on when it starts, any other value: off (0x295FB8; tone mode 4 of the bank)
  std::uint8_t pitchSpread;
  core::SampleRef sample;      // the sample, as the voice gets it (the V1 loader keeps the game's address in these four bytes until Q2: D614)
  std::uint16_t basePitch;
  std::uint16_t volume;
  std::uint16_t baseNote;      // copied to the voice
  std::uint16_t waitLimit;     // the ticks a request for this sound may wait in the announcer's queue (the halfword at +6 of the game's record: the bank's table gives it, 0 in most records; announcer_queue.h)
  core::SoundEnvelope envelope;  // copied to the voice: the tone's loudness envelope, by meaning
  std::array<std::uint8_t, 3> tailPadding{};  // not a field: the bytes the alignment of the record would leave unnamed, so that a copy, a comparison and a hash see them
};

// The reverb of one half of the voices (voices 0 to 23 and 24 to 47; docs/behaviour/fields-sound.md 14, 16): the
// attributes the game sets (libspu's `SpuReverbAttr`: a mask of what is set, the mode, the depth of each side, the delay and the feedback), the depth it is moving
// toward and the voices whose reverb is to be switched on or off at the next flush (bit n for voice 24 h + n).
struct SoundReverb {
  std::uint32_t flags;                   // bit 0 the mode, delay and feedback are to be set, bits 1 and 2 the left and right depth changed; the flush clears it
  std::int32_t mode;                     
  std::int16_t depthLeft, depthRight;    // the depth now; the flush moves it toward the target by at most 0x2000 a tick
  std::int32_t delay;                  
  std::int32_t feedback;               
  std::int32_t targetLeft, targetRight;
  std::uint32_t voicesOff, voicesOn;     // where `0x295FB8` records a voice's request; the flush sends them and clears them
};

// The master volume the flush sends when `fields` is not zero (the mask of what is set, the volume of each side).
struct SoundCommon {
  std::uint32_t fields;                  // bit 0 left, bit 1 right, bit 12 (assumed: the attributes the game sets with them); the flush clears it
  std::int16_t left, right;              
};

// A request slot of the game: the queue of waiting requests is a doubly linked list of them.
struct RequestSlot {
  std::uint32_t inUse;
  std::int32_t id;
  std::uint32_t age;           // the ticks the request has waited in the queue (the game's word `cleared`, set to 0 when queued)
  std::uint32_t volume;
  std::uint32_t ramp;
  SlotRef previous;
  SlotRef next;
};

// Where a clip of the table of sounds lies on the disc: an archive entry and, when the entry is a pack of clips, the section of the pack that is the clip.
inline constexpr std::uint32_t kWholeEntry = 0xFFFFFFFFu;
struct ClipSource {
  std::uint32_t entry;
  std::uint32_t section;  // `kWholeEntry` when the entry is the clip itself
  friend constexpr bool operator==(const ClipSource&, const ClipSource&) = default;
};

// The sizes of the sound's tables, the gaps between them in the game's memory (assumed: the records do not say how many there are): the table of sounds up to the table of
// ranges, the groups up to the streamed channels'. A lookup beyond them is a refusal.
inline constexpr std::size_t kSoundEntryCount = 912, kSoundGroupCount = 1387;

// An entry of the table of sounds (from id 0x1F40), read by the tree. The original's first word is an address in the sound processor's memory and its second the clip's
// length in pages of 256 bytes. In a state the loader made (K4 Q2) the first word is the number of the clip's place in `SoundData::clips` (no memory model: the program
// has no such memory) and the second is the same length; in a state read from an image (V1) the first is still the original's address. The tree passes both on in a
// `ChannelRestart`; the last three are numbers of the game's table.
struct SoundEntry {
  std::uint32_t firstWord, secondWord;
  std::uint32_t uncuttable;  // not 0: a request for the sound must not be cut in on the playing sound (it waits, or is dropped when it has waited past its limit)
  std::int32_t ageLimit;     // +0xC of the game's record: the age past which a waiting request for the sound is dropped when it is uncuttable (D707)
  std::int32_t waitLimit;    // +0x10: the ticks the announcer's channel must have been idle before a request for the sound starts is dropped
};

// What a request takes from the course and the front end, which are not the sound's: the byte (0x1E37440) that says the sound code takes the course to be busy and is the
// game's mode for the cars' sound (assumed role; the other busy byte, 0x1E373D0, is the second player's `PlayerSecondRecord::listenerSet`, held there only), the course
// position of the sound code (a node) and the byte that selects the row of the table of ranges (the table is `SoundData`'s). All `External`, but the selector, which the set-up writes from the loader's
// data (D690).
struct SoundCourse {
  std::int8_t soundMode;
  std::uint8_t rangeSelector;
  std::uint16_t positionNode;
};

// The game's words about sound that sit in the data section: stereo or not, the current channel, the flag word ramp 2 raises, the token the
// channels' words are compared with, and the sound that is playing with the queue of waiting requests.
struct SoundGlobals {
  std::uint32_t stereo;
  std::int32_t currentChannel;
  std::uint32_t musicHeld;
  std::uint32_t channelToken;
  SlotRef queueStart;          // the first waiting slot
  SlotRef queueEnd;
  std::uint32_t waitWord;      // set with the playing sound (assumed: the quantity the entries' wait test reads)
  std::int32_t soundId;
  std::int32_t idleTicks;      // the announcer's idle count: the ticks the channel has not been busy (0x2A0C90)
  std::int32_t driverOff;      // not zero while the driver takes no commands: the flush does nothing
  std::int32_t followCount;    // the cars' sound code writes it; over 22000 it scales down the volumes the flush moves the voices toward (0x294230)
};

}  // namespace kamata::sim
