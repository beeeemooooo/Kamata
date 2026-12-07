#pragma once
// The sound loader of a race (docs/behaviour/fields-sound.md 18, formats/SOUND_BANK.md 5): what the game's 0x2998D0 makes of the sound banks before a race, as the data
// `sim` reads. It makes the sound groups from the banks the mode needs (the tones of a bank, numbered from its table of sounds: 0x295490), the table of sounds from id 0x1F40
// (the announcer's and the effects' clips, chosen by the draws of `sim::drawSoundClipPicks`: 0x299820) and the table of ranges (0x29BDB8), and holds the pan weights the executable has. It reads from the user's disc
// and executable; the game's memory is not modelled: a sample is a `core::SampleRef`, a clip a `sim::ClipSource`.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/executable_image.h"
#include "assets/sound/sound_table.h"
#include "core/outcome.h"
#include "core/race_mode.h"
#include "load/race_data_load.h"
#include "sim/sim_data.h"
#include "sim/sound_clip_picks.h"

namespace kamata::load {

// A car's sound record before the load (the bytes at +0, +1 and +2 of the 0x90 bytes a car has from 0x1E36820): whether the car sounds, its model and its class. They pick the row of
// the table of engines (`loadEngineBanks`).
struct EngineCarSound {
  bool active = false;
  std::uint8_t model = 0, carClass = 0;
};

// The words of the game the sound loader reads: the hub's mode (+0) and course sub (+0x1C), the word at hub +0x364 (`RaceConfig::rampWord`), and the frame counter's value when
// the load starts (`SoundData::libraryAfterLoad` follows from it), and the cars' engines.
struct SoundLoadRequest {
  core::RaceMode mode = core::RaceMode::GrandPrix;
  std::int32_t courseSub = 0;
  std::int32_t rampWord = 0;
  std::uint32_t frameWord = 0;
  // The cars' engines (state 6 of the loader): the sound records of the 20 cars and the hub's word at +8 (0x1DBFCE8, the difficulty option). No car sounds by default: no engine bank is loaded.
  std::array<EngineCarSound, sim::kEngineCars> engineCars{};
  std::int32_t difficulty = 0;
  std::uint8_t rangeSelector = 0;  // the byte that selects the row of the table of ranges (the course group, 0x1E36810: `carSoundRecordsOf`)
};

// The groups one bank makes (0x295490): its tones in the order of the header's programs, the tone `n` the sound `table.firstSound + soundOffset + n` (the offset is 0x295490's first
// argument: 0, but 0x1E for the second player's engine). `bank` is the archive entry of the
// bank, whose samples the groups name. Fails for a program the game would not read (a used slot at or past the header's count), a sound number past the groups' table, a sound number past 0x3FF (where the original stops) and a bank no sample reference can name.
core::Status makeBankGroups(std::uint32_t bank, const assets::SoundBankTable& source, std::span<sim::SoundGroup> groups, std::uint32_t soundOffset = 0);

// The banks the menus have in sound memory (docs/status/k8/a1.md 1.2): the one the game loads at its start (`0x29C1D8`: the sounds 0 to 11) and the menus' set (`0x299718`: 550 to 565, 650, 700 to 702).
inline constexpr std::array<std::uint32_t, 4> kMenuBanks = {0x3D9, 0x3D5, 0x3DB, 0x3DD};
// The title's bank (`0x29A018` loads it at the title's build state, `0x29A0C0` releases it at its leave; docs/behaviour/title-screen.md 2.1): the sounds 97 to 99, the counter's cue among them. The logo's
// bank 0x3A3 makes the same sound numbers, so each is in the table only while its screen runs.
inline constexpr std::uint32_t kTitleBank = 0x38D;
// The Namco logo's bank (`0x2B65D0` loads it at the logo's install step, `0x2B6618` releases it at its state 2; docs/behaviour/logo-screen.md): the sounds 97 to 99, the jingle's pair 0x62 and 0x63 among them.
inline constexpr std::uint32_t kLogoBank = 0x3A3;
// The status report's car voice banks (`0x299F50(team * 2 + 0x3A5)`): 24 of them, three tones each (the sounds 750 to 752), which the loader brings in while the screen runs.
inline constexpr std::uint32_t kFirstTeamVoiceBank = 0x3A5, kTeamVoiceBankCount = 24;

// The music player's banks (`0x2A3E98`, set 4): 0x3DF and 0x3E1 (0x3E3 and 0x3E5 for the third time of day), then 0x3E7 and 0x3E9: the DJ's pairs and cues (the sounds 0x32 to 0x3B).
inline constexpr std::array<std::uint32_t, 6> kMusicPlayerBanks = {0x3DF, 0x3E1, 0x3E3, 0x3E5, 0x3E7, 0x3E9};

// One group a bank makes: the sound number it is and its record.
struct BankGroup {
  std::uint32_t sound = 0;
  sim::SoundGroup group;
};

// The groups of one bank (`makeBankGroups` and the tones' sound numbers), for a bank that is brought in while the program runs.
core::Outcome<std::vector<BankGroup>> loadBankGroups(std::uint32_t bank, const EntryReader& readEntry);

// What every sound load reads after the banks: the streams' extents and the options' levels, the ramps' levels, the stereo word and the pan weights (made once for the race's loader and the menus').
core::Status loadSharedSoundTables(const assets::ExecutableImage& image, sim::SoundData& data);

// The sound tables of the game's menus: the groups of `kMenuBanks` and the shared tables (no clips, ranges or cars).
core::Outcome<sim::SoundData> loadMenuSoundData(const assets::ExecutableImage& image, const EntryReader& readEntry);

// The state of the C library's generator the sound loader leaves for a load that starts when the frame counter holds `frameWord` (`SoundData::libraryAfterLoad`): the seed, frame word + 1,
// and the loader's draws; the state a race starts from, before the cars' sound's own start draws.
std::uint32_t libraryStateAfterLoad(core::RaceMode mode, std::uint32_t frameWord);

// The race's sound tables for the user's disc: the groups, the entries, the clips, the ranges and the generator's state.
core::Outcome<sim::SoundData> loadSoundData(const assets::ExecutableImage& image, const SoundLoadRequest& request, const EntryReader& readEntry);

}  // namespace kamata::load
