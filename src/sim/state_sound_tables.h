#pragma once
// The sound stages' view of the state (sound_tables.h): the allocator's records are `SimState::sound`, the sound bank's tables are `SimData::sound`, and what the
// original reads through pointers is named by a number: a handle is a `HandleRef` (sound_record.h: the voice's own handle word or the game's), a request slot a
// `SlotRef` (the slot's number plus one), the current channel the one record the state holds. A number outside its table, or a channel the state does not hold,
// is a refusal (`SimFault`): the original reads whatever the memory has there.
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>

#include "core/library_random.h"
#include "sim/course.h"
#include "sim/sim_data.h"
#include "sim/sim_fault.h"
#include "sim/sound_record.h"
#include "sim/sound_state.h"
#include "sim/sound_tables.h"
#include "sim/random.h"

namespace kamata::sim {

class StateSoundTables {
 public:
  StateSoundTables(SoundState& sound, const SoundData& data) : sound_(sound), data_(data) {}

  SoundVoice& voice(std::int32_t n) { return at(sound_.voices, n, "a voice"); }
  VoiceStateWord& stateWord(std::int32_t n) { return at(sound_.voiceStates, n, "a voice's state word"); }
  SoundRamp& ramp(std::int32_t n) { return at(sound_.ramps, n, "a ramp"); }
  const SoundGroup& group(std::int32_t n) { return atConst(sound_.groups, n, "a group"); }
  StreamState& streams() { return sound_.streams; }
  RequestSlot& requestSlot(std::int32_t n) { return at(sound_.requestSlots, n, "a request slot"); }
  const SoundEntry& entry(std::int32_t id) { return atConst(data_.entries, id - kSoundTableFirstId, "an entry of the table of sounds"); }
  SoundHandle& handle(HandleRef ref) {
    if (ref == kGameHandleRef) return sound_.handles[sound_.handles.size() - 1];
    if (car_handle::names(ref)) return sound_.carHandles[car_handle::indexOf(ref)];
    if (ref == 0 || ref > sound_.voices.size()) refuse("a handle that is neither a voice's, the game's nor the cars' sound's");
    return sound_.handles[ref - 1];
  }
  SoundGlobals& globals() { return sound_.globals; }
  // The pan table the level setters take (a weight number to a level, `SoundData::panWeight`): the one the tree's, the flyover's, the set-up's and the flow's calls all use.
  auto panTable() const {
    return [&data = data_](std::uint32_t weight) { return data.panWeight(weight); };
  }
  SoundReverb& reverb(std::int32_t half) { return at(sound_.reverbs, half, "a reverb"); }
  SoundCommon& common() { return sound_.common; }
  HandleRef gameHandle() const { return kGameHandleRef; }
  SlotRef slotRef(std::int32_t n) const {
    if (n < 0 || static_cast<std::size_t>(n) >= sound_.requestSlots.size()) refuse("a request slot");
    return static_cast<SlotRef>(n) + 1;
  }
  RequestSlot& slotAt(SlotRef ref) {
    if (ref == 0 || ref > sound_.requestSlots.size()) refuse("a request slot reference");
    return sound_.requestSlots[ref - 1];
  }

 private:
  [[noreturn]] static void refuse(const char* what) { throw SimFault(std::string("sound: ") + what + " outside what the state holds"); }
  template <class Table>
  static typename Table::value_type& at(Table& table, std::int32_t n, const char* what) {
    if (n < 0 || static_cast<std::size_t>(n) >= std::size(table)) refuse(what);
    return table[static_cast<std::size_t>(n)];
  }
  template <class Table>
  static const typename Table::value_type& atConst(const Table& table, std::int32_t n, const char* what) {
    if (n < 0 || static_cast<std::size_t>(n) >= std::size(table)) refuse(what);
    return table[static_cast<std::size_t>(n)];
  }

  SoundState& sound_;
  const SoundData& data_;
};

static_assert(SoundTables<StateSoundTables>);

// What a request takes from the course and the front end (sound_request_stage.h `Course`): the busy bytes, and whether the course position of the sound code is in
// the range the table gives for the course's direction and the selector byte. `direction` is the race's course word (0 or 1: a row of the table for each). `secondViewOn` is the
// byte 0x1E373D0, the second player's `listenerSet`, which `SimState::playerSeconds` holds: the sound's other busy byte.
class StateSoundCourse {
 public:
  StateSoundCourse(const SoundCourse& course, bool secondViewOn, const SoundData& data, std::uint32_t direction, std::int32_t nodeCount)
      : course_(course), secondViewOn_(secondViewOn), data_(data), direction_(direction), nodeCount_(nodeCount) {}

  bool busy() const { return secondViewOn_ || course_.soundMode != 0; }
  bool positionInRange() const {
    if (direction_ >= kSoundRangeDirections || course_.rangeSelector >= kSoundRangeSelectors) throw SimFault("sound: a range outside the table of ranges");
    const SoundRange& range = data_.ranges[static_cast<std::size_t>(direction_) * kSoundRangeSelectors + course_.rangeSelector];
    return nodeInRingRange(course_.positionNode, range.second, range.first, nodeCount_);
  }

 private:
  const SoundCourse& course_;
  bool secondViewOn_;
  const SoundData& data_;
  std::uint32_t direction_;
  std::int32_t nodeCount_;
};

// The C library's random state in `SimState`, as the sound start draws from it.
class LibraryRandomView {
 public:
  explicit LibraryRandomView(std::uint32_t& state) : state_(state) {}
  std::uint32_t value() {
    core::LibraryRandomStream stream{state_};
    const std::uint32_t drawn = stream.value();
    state_ = stream.state;
    return drawn;
  }

 private:
  std::uint32_t& state_;
};

}  // namespace kamata::sim
