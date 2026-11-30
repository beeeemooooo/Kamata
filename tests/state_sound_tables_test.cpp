// The sound stages' view of the state (src/sim/state_sound_tables.h): handles and request slots named by number, the one current channel, the tables of the sound
// bank by index, the course words of a request and the library's random state. A number outside what the state holds is a refusal.
#include <cstdint>
#include <cstdio>
#include <memory>

#include "check.h"
#include "sim/events.h"
#include "sim/sim_data.h"
#include "sim/sim_fault.h"
#include "sim/sim_state.h"
#include "sim/state_sound_tables.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

template <class Fn>
bool refuses(Fn&& fn) {
  try {
    fn();
  } catch (const SimFault&) {
    return true;
  }
  return false;
}

void testHandles() {
  auto state = std::make_unique<SimState>();
  const SoundData data;
  StateSoundTables tables(state->sound, data);
  CHECK(tables.gameHandle() == kGameHandleRef);
  tables.handle(kGameHandleRef).word = 7;
  tables.handle(1).word = 3;       // the handle of voice 0
  tables.handle(48).word = 5;      // the handle of voice 47
  CHECK(state->sound.handles[48].word == 7 && state->sound.handles[0].word == 3 && state->sound.handles[47].word == 5);
  CHECK(refuses([&] { tables.handle(0); }));   // no handle
  CHECK(refuses([&] { tables.handle(car_handle::kFirst + car_handle::kCount); }));  // beyond the cars' sound's
  tables.handle(car_handle::rain(1)).word = 9;  // a handle of the cars' sound: its own word, apart from the voices'
  CHECK(state->sound.carHandles[car_handle::indexOf(car_handle::rain(1))].word == 9 && state->sound.handles[48].word == 7);
}

void testSlotsAndChannel() {
  auto state = std::make_unique<SimState>();
  const SoundData data;
  StateSoundTables tables(state->sound, data);
  CHECK(tables.slotRef(0) == 1 && tables.slotRef(7) == 8);
  CHECK(&tables.slotAt(tables.slotRef(3)) == &tables.requestSlot(3));
  CHECK(refuses([&] { tables.slotRef(8); }) && refuses([&] { tables.slotAt(0); }) && refuses([&] { tables.slotAt(9); }));
  state->sound.streams.slots[2].state = 1;
  CHECK(&tables.streams() == &state->sound.streams && tables.streams().slots[2].state == 1);
}

void testTables() {
  auto state = std::make_unique<SimState>();
  SoundData data;
  state->sound.groups[2].priority = 9;
  data.entries.resize(2);
  data.entries[1].uncuttable = 4;
  StateSoundTables tables(state->sound, data);
  CHECK(tables.group(2).priority == 9 && refuses([&] { tables.group(static_cast<std::int32_t>(kSoundGroupCount)); }) && refuses([&] { tables.group(-1); }));
  CHECK(tables.entry(kSoundTableFirstId + 1).uncuttable == 4);
  CHECK(refuses([&] { tables.entry(kSoundTableFirstId + 2); }) && refuses([&] { tables.entry(kSoundTableFirstId - 1); }));
  CHECK(refuses([&] { tables.voice(48); }) && refuses([&] { tables.ramp(16); }) && refuses([&] { tables.stateWord(-1); }));
}

void testCourse() {
  SoundData data;
  data.ranges[1 * kSoundRangeSelectors + 2] = {20, 10};  // the course's second direction, selector 2: the range from node 10 to node 20 (ordered by the kernel)
  SoundCourse course{};
  course.rangeSelector = 2;
  course.positionNode = 15;
  StateSoundCourse in(course, false, data, 1, 100);
  CHECK(!in.busy() && in.positionInRange());
  course.positionNode = 30;
  CHECK(!StateSoundCourse(course, false, data, 1, 100).positionInRange());
  course.soundMode = -1;
  CHECK(StateSoundCourse(course, false, data, 1, 100).busy());
  course.soundMode = 0;
  CHECK(StateSoundCourse(course, true, data, 1, 100).busy());  // the second view's byte alone is busy too
  course.soundMode = -1;
  course.rangeSelector = 7;
  CHECK(refuses([&] { StateSoundCourse(course, false, data, 1, 100).positionInRange(); }));
  course.rangeSelector = 0;
  CHECK(refuses([&] { StateSoundCourse(course, false, data, 2, 100).positionInRange(); }));
}

void testRandom() {
  std::uint32_t state = 12345;
  LibraryRandomView view(state);
  kamata::core::LibraryRandomStream expected{12345};
  const std::uint32_t first = view.value(), second = view.value();
  CHECK(first == expected.value() && second == expected.value() && state == expected.state);
}

}  // namespace

int main() {
  testHandles();
  testSlotsAndChannel();
  testTables();
  testCourse();
  testRandom();
  std::printf(g_failures ? "%d check(s) failed\n" : "state sound tables tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
