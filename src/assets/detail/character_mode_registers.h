#pragma once
// Internal to `assets` and its checks: the register writes `0x232328` makes for a part of each draw mode, from which `characterDrawMode` is decoded (docs/formats/CINEMATIC.md 7.7). The game's register numbers live only
// here and in `cinematic_character_draw.cpp`; the lockstep test includes this header to compare them with the oracle's record lists. Nothing else includes it.
#include <cstdint>
#include <span>

namespace kamata::assets {

struct CharacterRegisterWrite {
  std::uint64_t value = 0;
  std::uint8_t reg = 0;
};

// The (value, register) pairs of mode `mode`'s block, after the three every part starts with (its own texture register, 0x60 into TEX1_2, 0 into CLAMP_2). Empty for a mode above 5.
std::span<const CharacterRegisterWrite> characterModeRegisters(std::uint32_t mode);

// The records `0x233AF0` builds in the part set's memory (the second record `+8` and the reflection record `+0xC` of a part, `0x2339C8`): each a list of register writes (its texture register first) and the size its
// environment coordinates are scaled by. `address` is where the game keeps it, which the checks compare with the oracle's RAM image.
struct CharacterExtraRecord {
  std::uint32_t address = 0;
  std::span<const CharacterRegisterWrite> entries;
  float width = 0.0f, height = 0.0f;
};
std::span<const CharacterExtraRecord> characterExtraRecords();

// The addresses of the records a part uses (0: none): the prelude is the part's `+8`, the environment its `+0xC`.
struct CharacterPartRecords {
  std::uint32_t prelude = 0, environment = 0;
};
CharacterPartRecords characterPartRecords(std::uint32_t part);

}  // namespace kamata::assets
