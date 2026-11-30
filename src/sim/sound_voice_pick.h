#pragma once
// Choosing a voice for a new sound (0x295D60): the group of the sound says which voices may serve (all 48, the first 24 or the last 24),
// and each voice is ranked by what it is doing; the first voice of the highest rank wins, and a voice that is busy in another group is
// taken only if that group's priority number is greater than the new sound's (the largest number first). The roles and the names of the ranks are
// assumed from the arithmetic. A pure function of values: `candidateOf(voice)` is the callable that reads a voice; the records are in
// tests/v1/thunks/sound_map.h and docs/behaviour/fields-sound.md 8.
#include <cstdint>
#include <optional>

#include "sim/sound_voice.h"

namespace kamata::sim {

// What the choice looks at in a voice.
struct VoiceCandidate {
  bool locked;
  bool inGroupAndUsed;       // 0x295D00 for the new sound's group
  bool sameBank;             // 0x295CC8 of the new sound's pan and the voice's
  bool free;                 // the voice's slot word is -1: it is not in use
  std::int32_t tableState;   // the voice's word of the state table
  std::int32_t voiceState;
  std::uint8_t groupPriority;  // the priority of the voice's own group
};

// The ranks, highest first. A voice of a higher rank replaces the best so far; one of the same or a lower rank does not.
inline constexpr std::int32_t kRankSameGroup = 12;  // already used by the group, on the same bank
inline constexpr std::int32_t kRankFree = 10;
inline constexpr std::int32_t kRankIdle = 7;        // in use (the slot word is not -1), but the state table has nothing for it
inline constexpr std::int32_t kRankGroupUse = 3;    // used by the group on the other bank
inline constexpr std::int32_t kRankEnding = 2;
inline constexpr std::int32_t kRankStealable = 1;   // busy in a group of lower priority
inline constexpr std::int32_t kNoRank = -1;

struct VoiceRange {
  std::int32_t first, end;
};

// The voices a group may use, by the kind byte of the group (a raw number, see the debt register): 0 all, 1 the first half, 2 the last half,
// any other none.
inline std::optional<VoiceRange> voicesForGroupKind(std::int32_t kind) {
  switch (kind) {
    case 0: return VoiceRange{0, kVoiceCount};
    case 1: return VoiceRange{0, kVoicesPerHalf};
    case 2: return VoiceRange{kVoicesPerHalf, kVoiceCount};
    default: return std::nullopt;
  }
}

namespace voice_pick_detail {
struct Best {
  std::int32_t voice = -1;
  std::int32_t rank = kNoRank;
  std::int32_t stealPriority = 0;  // the priority number of the stealable voice held (the original starts it at 0x200, never compared)

  void offer(std::int32_t candidate, std::int32_t candidateRank) {
    if (rank < candidateRank) {
      rank = candidateRank;
      voice = candidate;
    }
  }
  // A voice busy in a group of lower priority: the first is taken, then one whose group has a larger priority number.
  void steal(std::int32_t candidate, std::uint8_t priority) {
    if (rank != kRankStealable || stealPriority < priority) {
      stealPriority = priority;
      voice = candidate;
      rank = kRankStealable;
    }
  }
};
}  // namespace voice_pick_detail

template <class CandidateOf>
std::optional<std::int32_t> pickVoice(std::int32_t groupKind, std::uint8_t requestPriority, CandidateOf candidateOf) {
  const std::optional<VoiceRange> range = voicesForGroupKind(groupKind);
  if (!range) return std::nullopt;
  voice_pick_detail::Best best;
  for (std::int32_t voice = range->first; voice < range->end; ++voice) {
    const VoiceCandidate c = candidateOf(voice);
    if (c.locked) continue;
    if (c.inGroupAndUsed && c.sameBank) {
      best.offer(voice, kRankSameGroup);
    } else if (c.free) {
      best.offer(voice, kRankFree);
    } else if (c.tableState == 0) {
      best.offer(voice, kRankIdle);
    } else if (c.inGroupAndUsed) {
      best.offer(voice, kRankGroupUse);
    } else if (c.tableState == kStatusEnded || c.voiceState == kKeyOff) {
      best.offer(voice, kRankEnding);
    } else if (best.rank < kRankEnding && requestPriority < c.groupPriority) {
      best.steal(voice, c.groupPriority);
    }
  }
  if (best.voice == -1) return std::nullopt;
  return best.voice;
}

}  // namespace kamata::sim
