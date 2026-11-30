#pragma once
// The cars' engine banks of a race (docs/behaviour/car-sound.md 4.1): what state 6 of the sound loader (0x299540, with 0x2A01F0, 0x2A00D8 and 0x29FFE8) makes after the banks of
// the mode. For each car of the race that sounds, in the car's order, the row of the executable's table that its model and class pick names an engine; an engine not loaded yet
// has its bank read: the tones of the bank's sounds make sound groups as every other bank's do (`makeBankGroups`, from the sound number the bank's table starts at, 0x1E on for the second player's car, [assumed: no recording has it]), and the
// third section of the table's entry (the engine's layers) becomes a `sim::EngineBank`, kept in a block of its own in the order the banks are made.
#include "assets/executable_image.h"
#include "core/outcome.h"
#include "load/sound_load.h"
#include "sim/sim_data.h"

namespace kamata::load {

// The two tables of rows (0x311270 for the first two cars, 0x311978 for the others) as the executable has them.
core::Outcome<sim::EngineSoundTables> readEngineSoundTables(const assets::ExecutableImage& image);

// A car's sound record as the loader leaves it (0x299540 clamps the bytes in place, then picks the row by them): a car's model above 14 is taken as 14 and its class above 2 as 2,
// and in the duel with the hub's word +8 equal to 4 (never, for a race a menu starts: engine_bank_load.cpp) the other cars' (from the third) models from 6 are moved down by 6 and their class is 0. A car that does not sound is not touched.
EngineCarSound loadedCarSound(std::size_t car, const EngineCarSound& sound, const SoundLoadRequest& request);

// Reads the banks the race's cars use and adds their groups to `data.groups` and their layers to `data.engineBanks` and `engineBankOf`; `data.engineSounds` is read here too. The
// cars' records as `loadedCarSound` leaves them are `data.carSounds` (the set-up writes them into the state). Fails for a row that names no engine, an engine number past the game's table, a bank no group can name and a table
// entry that is not a bank's table with an engine's layers.
core::Status loadEngineBanks(const assets::ExecutableImage& image, const SoundLoadRequest& request, const EntryReader& readEntry, sim::SoundData& data);

}  // namespace kamata::load
