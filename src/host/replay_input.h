#pragma once
// A replay of the pad driver's race, opened and read (docs/formats/REPLAY.md): the checks that every user of the file makes once, and the host's input of a record.
// `kamata --race` and the test tools that make or follow a replay take this and `race_start.h` (register row D69).
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "core/live_sound_steps.h"
#include "core/outcome.h"
#include "core/replay.h"
#include "host/race_start.h"
#include "sim/race_run.h"

namespace kamata::host {

// The tick's own record of the pad driver's replay (`ReplayHeader::tick_record_size`): none, a file that records no pause choice (the host derives one from the pads: files made from the oracle's
// traces and tree recordings hold only pads), or one byte, the FINAL pause choice of the tick (`sim::PauseInput`, after the host's derivation or the menu), which a replay uses as it is.
inline constexpr std::uint8_t kPauseChoiceBytes = 1;
// Version 4's tick record when the player changed the volumes in the race: the pause byte, then the three steps in force at the tick (the pause's sound page changes them; the file holds the whole set so a tick is read alone).
inline constexpr std::uint8_t kPauseAndStepsBytes = 4;

struct PadDriverReplay {
  core::Replay replay;
  RaceStart start;
  sim::PadSetups setups{};
};

// Decodes the file and its two blocks; refuses what is not a race of the pad driver: a record or port size that is not the sample's, a start block or controls block that does not
// read, a seed in the header that is not the start block's, and (a file that records pause choices) a tick whose byte is no choice, naming the record.
core::Outcome<PadDriverReplay> openPadDriverReplay(std::span<const std::uint8_t> bytes);

// The pause choice record `t` carries when the file records choices (its byte is authoritative, a recorded None included: no derivation from the pads then); nothing when it records none.
std::optional<sim::PauseInput> recordedPauseChoice(const PadDriverReplay& r, std::size_t t);

// The volume steps in force at record `t` when the file records them (a 4-byte tick record); nothing when it does not (the start block's steps hold for the whole race).
std::optional<core::LiveSoundSteps> recordedSoundSteps(const PadDriverReplay& r, std::size_t t);

// The host's input of record `t`: its samples, the frame word counting one a record from the start block's, the intro's end. Refuses a record the file does not have and a
// sample that is not one.
core::Outcome<sim::TickInput> tickInputOf(const PadDriverReplay& r, std::size_t t);

}  // namespace kamata::host
