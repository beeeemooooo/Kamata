#pragma once
// The records a race starts from, as the game's race set-up `0x27FCD8` copies them from the career's tables into the hub (hub +0x994 the best lap to beat, +0x998 the three sections the Time Attack beats; D1947 4).
// The game indexes by mode: the Grand Prix by round (class 0, `0x1E2D37C`) or by course kind (`0x1E2D39C`), the Duel by opponent (`0x1E2F07C`), the Time Attack by its class (`0x1E2D14C`, the runner's `kVariant`)
// and course kind (the best lap `0x1E2D410`, the three sections `0x1E2DCD0`), the Free Run by class and course group, the two-player race by course kind in class 0 (case 6 at `0x27FEA0`), Pac-Man's single word
// (`0x1E2F320`); the 99 Trial's is a constant (599999) that the host keeps as its default. The copy of the sections is unconditional in the game; the `valid` flags are Kamata's own guard for a record that was
// never initialised (a bare `Record{}`): the new-record initialiser (`record_initialiser.cpp`) always writes the sectors, so a played or created career never trips it.
#include <array>
#include <cstdint>

#include "career/record.h"
#include "core/race_mode.h"

namespace kamata::career {

struct RecordedStart {
  std::uint32_t lap = 0;                       // 0: the table holds no record (the host keeps its default start value)
  std::array<std::uint32_t, 3> sections{};
  bool has_sections = false;                   // the Time Attack's three sections, when the record holds them
};

// `grand_prix_class` is the class word (the Duel's opponent), `variant` the Time Attack class; `course` the course group, `reverse` the direction.
RecordedStart recordedStart(const Record& record, core::RaceMode mode, std::uint32_t grand_prix_class, std::uint32_t round, std::uint32_t course, bool reverse, std::uint32_t variant);

}  // namespace kamata::career
