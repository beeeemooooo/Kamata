#pragma once
// Which archive entries a HUD kind loads, and what the executable's sprite table says (docs/formats/HUD.md 1 and 2). The kind is the number the
// game gives a player's HUD (the car's tachometer and the race's panel set); the loader of the game (state machine at 0x251710) takes one file of
// each of three families, chosen by four tables of the executable, indexed by the kind.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "assets/sprite_sheet.h"
#include "core/outcome.h"

namespace kamata::assets {

// The largest HUD kind (the tables hold 28 words; the game's own largest kind is 0x1A).
constexpr std::int32_t kLargestHudKind = 0x1A;
// The kind the two-player race gives both players' HUD (`0x251710` forces it in race mode 6: the 28th table word, beyond the game's own largest kind of the one-player races).
constexpr std::int32_t kTwoPlayerHudKind = 0x1B;
// The kind whose tachometer shows the revs in digits (a sweep gauge: `0x2524E0` draws them, and `0x2538F0` draws its sprite `kind | 1` before the pointer), and the one whose gear sprite is a reel (a needle
// kind: formats/HUD.md 7). The last kind that loads a needle file: the needle kinds are 0 to 5 and 12 to this one but the rev digits'.
constexpr std::int32_t kRevDigitsHudKind = 0x13, kGearReelHudKind = 0x14, kLastNeedleHudKind = 0x15;
constexpr bool isHudKind(std::int32_t kind) { return kind >= 0 && (kind <= kLargestHudKind || kind == kTwoPlayerHudKind); }

// The files of one kind, in the order the game loads them (needle file or tachometer file, then the first and the second panel file: the record's +0x14 and +0x18; the game draws with the second first,
// `composeHudSheets`). The needle file holds the
// tachometer's pointer (the revs-to-angle rule and a mesh, needle_file.h); the tachometer file and the panel files are pictures (HUD.md 3).
enum class FirstFile : std::uint8_t { Needle, Tachometer, None };

struct HudFiles {
  std::int32_t kind = 0;
  FirstFile first = FirstFile::Tachometer;   // the first file: a needle file (kinds 0 to 5 and the ones the game's test names), a tachometer file, or none (the two-player kind: its table word is -1, the game loads a stray entry it never draws, and its tachometer is sprites of the panel files alone)
  std::uint32_t firstEntry = 0;            // the archive entry of the needle file or of the tachometer file
  std::uint32_t panelEntries[2] = {0, 0};  // the archive entries of the two panel files
  bool firstIsNeedleFile() const { return first == FirstFile::Needle; }
  bool hasFirstFile() const { return first != FirstFile::None; }
};

// Whether the game's loader gives the kind a needle file (kinds 0 to 5 and 12 to 21 but 0x13); the other kinds load a tachometer file.
bool loadsNeedleFile(std::int32_t kind);

// The HUD kind of a car, from the class and variant words of the player's menu block (hub +0xC0 and +0xC4): `class * 3 + variant` for a class under 6, else `class + 12`. This is the word `0x21AAB8` stores at +0xE0
// of the hub (+0x20 of the player's block), which `0x217678` hands to the HUD loader `0x251710`: every car has a kind of its own, and with it its tachometer's face, its pointer's file and its red zone. Fails, saying which
// words, for a car whose kind is not one of the game's 27 (0 to 0x1A).
core::Outcome<std::int32_t> hudKindOfCar(std::int32_t carClass, std::int32_t variant);

// The two-player tachometer's red zones (`0x2524E0`, kind 0x1B): 26 words by `class * 3 + variant` (a class under 6) or `class + 12`: 24 read from the executable, then the two immediates the
// function stores itself (7000 and 8500 revs).
constexpr std::size_t kRevBandWords = 26;
constexpr std::int32_t kRevBandWord24 = 0x1B58, kRevBandWord25 = 0x2134;   // the two immediates (7000 and 8500 revs)
core::Outcome<std::array<std::int32_t, kRevBandWords>> readHudRevBands(const ExecutableImage& image, const HudRelease& release);

core::Outcome<HudFiles> hudFilesOfKind(const ExecutableImage& image, const HudRelease& release, std::int32_t kind);

// One record of the sprite table: the picture's texture register value (the sheet it is cut from), the offset the sprite is drawn at, the corner of
// its cell in the sheet and the size of one cell (docs/formats/HUD.md 2).
using HudSprite = SpriteRecord;   // the executable keeps one record type for the HUD's sprites and the menus' (assets/sprite_sheet.h)

core::Outcome<std::vector<HudSprite>> readHudSprites(const ExecutableImage& image, const HudRelease& release);

}  // namespace kamata::assets
