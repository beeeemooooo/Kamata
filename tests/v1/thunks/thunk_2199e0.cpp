#include <array>
#include <cstddef>

#include "random_record.h"
#include "car_body_map.h"
#include "sim/car_body.h"
#include "car_build_record.h"

namespace kamata::v1 {

// The physics of the car a0 from the specification a1 (sim::applyBodyPhysics for the body's words, the wheels' suspension among them, sim::setCarPhysics for the rest); a2 chooses the stream the car's own stream is seeded from: zero the first
// of the game, otherwise the second. Like the original, it scales the specification's handling record once, at the first car built from it (its flag word
// is zero until then; sim::scaleHandling does it for the loader, here the thunk applies it to the guest records through their maps). The refs are guest
// pointers: the handling record is 0xD0 into the specification, the engine data 0x1C. The original ends by calling the cache flush, which Kamata does not
// have.
void thunk_2199e0(Call& call) {
  const std::uint32_t car = call.argument(0), specAddress = call.argument(1);
  const sim::CarSpec specBefore = readRecord<sim::CarSpec>(call, specAddress, kCarSpecMap);
  sim::CarSpec spec = specBefore;
  const std::uint32_t handlingAddress = specAddress + spec_layout::kHandlingInData;
  const sim::Handling handlingBefore = readRecord<sim::Handling>(call, handlingAddress, kHandlingMap);
  sim::Handling handling = handlingBefore;
  sim::scaleHandling(handling, spec.handlingScaled, car_build::physicsConstants(call));
  const sim::Car before = readRecord<sim::Car>(call, car, kCarMap);
  sim::Car after = before;
  const sim::CarBody bodyBefore = readRecord<sim::CarBody>(call, car, kCarBodyMap);
  sim::CarBody body = bodyBefore;
  const std::uint32_t wordsAddress = call.globalPointer() - kGlobalWordsBelowGp;
  const sim::GlobalWords wordsBefore = readRecord<sim::GlobalWords>(call, wordsAddress, kGlobalWordsMap);
  sim::GlobalWords words = wordsBefore;
  const bool second = call.argument(2) != 0;
  sim::RandomStream stream{second ? words.randomSecond : words.randomFirst, call.readFloat(call.globalPointer() - random_memory::kFractionDivisor)};
  sim::ModelTravel startTravel{};  // the model's travel that 0x219588 left in each wheel's travelMax, before the wheel size is added to it
  for (std::size_t i = 0; i < sim::kWheelCount; ++i) startTravel[i] = bodyBefore.wheels[i].travelMax;
  sim::applyBodyPhysics(
      body, spec, specAddress, car_build::physicsConstants(call), startTravel, [](std::uint32_t ref) { return ref + spec_layout::kHandlingInData; },
      [](std::uint32_t ref) { return ref + spec_layout::kEngineInData; });
  sim::setCarPhysics(after, startTravel, stream);
  (second ? words.randomSecond : words.randomFirst) = stream.state;
  writeChanges(call, specAddress, specBefore, spec, kCarSpecMap);
  writeChanges(call, handlingAddress, handlingBefore, handling, kHandlingMap);
  writeChanges(call, car, before, after, kCarMap);
  writeChanges(call, car, bodyBefore, body, kCarBodyMap);
  writeChanges(call, wordsAddress, wordsBefore, words, kGlobalWordsMap);
}

}  // namespace kamata::v1
