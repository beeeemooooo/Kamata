#pragma once
// The tick's batch of the oracle's sound trace (docs/formats/ORACLE_SOUND.md 4): the words the game sends its driver in one call (number 0xFFFE), cut into the
// commands they are. This is the driver's encoding, which only the test and tool side knows (K4_PLAN decision 2): nothing under `src` includes it.
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::oracle_import {

constexpr std::uint32_t kSoundBatchCall = 0xFFFE;

// The commands a batch can hold, by their number.
enum class SoundBatchCommandNumber : std::uint32_t {
  SelectCore = 0x0002,          // the core the next commands are for
  Key = 0x0005,                 // on or off, a mask of voices
  Reverb = 0x0006,              // on or off
  ReverbDepth = 0x000A,         // left, right
  ReverbVoices = 0x000B,        // on or off, a mask of voices
  StreamTransfer = 0x0202,      // two words
  KeyStatus = 0x6418,           // one word
  CommonAttributes = 0x7128,    // a record of 10 words
  VoiceAttributes = 0x7240,     // a record of 16 words
  ReverbMode = 0x7314           // a record of 5 words
};

struct SoundBatchCommand {
  std::uint32_t number = 0;
  std::vector<std::uint32_t> words;  // what follows the number
};

// Cuts the batch's bytes into commands, up to its end word (0xFFFFFFFF). Fails for a number that is not in the list above (the message says the number and its
// place), a command that runs past the bytes, and a batch with no end word: a translator that skipped what it did not know would agree with anything.
core::Outcome<std::vector<SoundBatchCommand>> splitSoundBatch(std::span<const std::uint8_t> sent);

}  // namespace kamata::oracle_import
