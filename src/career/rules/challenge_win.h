#pragma once
// What the career gains from a won Duel (the challenge, race mode 1) and a won Eat It race (mode 5): rules of the results handlers `0x26D890` (state 0xC, the winner page's NEXT) and `0x2730A8` (state 0xD, the scene's
// fade in), K8 results scenes (docs/status/k8/results-scenes.md). Each function is one piece of the game's block, in its order; the results screens make the awards (`0x251240`) and the chances helper (`0x273FA8`)
// between them, as the game does.
#include <cstdint>

#include "career/record.h"

namespace kamata::career {

inline constexpr int kFifthOpponent = 4;        // the last of the five opponents (the last challenge)

// The opponent's win count, saturating at 99 (`0x1E2D196 + opponent`).
void addChallengeWin(Record& record, int opponent);

// The Duel's records (`mode1_best[opponent]`, the game's quirk kept): the best lap is taken when lower, and the total is replaced by the race's time when the race's best lap is lower than the stored TOTAL. The
// game asks `0x27FC88` for the best lap before each compare and again before the lap's store: `lapStored` says whether that third call is made.
struct DuelBests {
  bool lapStored = false;
};
DuelBests storeDuelBests(Record& record, int opponent, std::int32_t bestLap, std::uint32_t raceTime);

// The class's challenge won: when its state is "available" it becomes "won" and the opponent's event flag (`done_flags_b[3 + opponent]`) is set; true then (the caller takes the chances and goes on with the steps
// below), false when the state was anything else (nothing changes, nothing follows).
bool winChallengeClass(Record& record, int challenge_class, int opponent);

// After a class won: when the five classes' states add up to 12 (the first four won, the fifth not yet open) the fifth opens ("available") and the open count rises: true then (award 0x2A follows).
bool openLastChallenge(Record& record);

// The fifth opponent's win: the mode list's sixth item opens (and the count of open modes rises), once: true when it was opened now (award 0x2B follows).
bool openSixthMode(Record& record);

// Another opponent's win: its car (`0x12 + opponent`) is won, becomes the selected car and the new car's notice is set (award 0x32 follows).
void claimChallengeCar(Record& record, int opponent);

// The Eat It win (`0x2730A8` state 0xD, its fade's end): the special win count (saturating at 99), the flags it sets (mode 5 done, the four cars 23 to 26 won) and nothing else.
void recordEatItWin(Record& record);

}  // namespace kamata::career
