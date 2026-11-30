#include "v4/car_sound_entry_step.h"

#include <cstring>

#include "sim/car_sound_step.h"
#include "sim/course_data.h"
#include "sim/sim_fault.h"
#include "v4/captured_image.h"

namespace kamata::v4 {
namespace {

constexpr std::uint32_t kGp = v1::image_layout::kGlobalPointer;
constexpr std::uint32_t kMostNodes = 0x4000;
// The words the camera and the listener's store leave for the cars' sound (docs/behaviour/car-sound.md 5).
constexpr std::uint32_t kCameraMode = 0x1DC0B14, kFocalLength = 0x1DE0CB0, kListenerPose = 0x1E37370, kListenerDirection = 0x1E37390, kListenerVelocity = 0x1E373A0;

// The course as the captured memory has it: the tables the global pointer's words name, read for every node (a node the window did not read holds zeros).
sim::Course courseOf(const CapturedImage& image) {
  sim::Course course;
  const std::uint32_t count = image.word(kGp - 0x592C), points = image.word(kGp - 0x591C), segments = image.word(kGp - 0x5920), flags = image.word(kGp - 0x5614);
  const auto fits = [](std::uint32_t at, std::uint32_t bytes) { return at != 0 && at < CapturedImage::kRamBytes && bytes <= CapturedImage::kRamBytes - at; };
  // A window that did not read the node count does not need it (the original reads a node's word by the table's pointer): the table is then taken to have the most nodes the game's
  // tables hold, and what the window did not capture is zero.
  const std::uint32_t nodes = count != 0 && count <= kMostNodes ? count : kMostNodes;
  course.nodes.resize(nodes);
  course.segments.resize(nodes);
  course.flags.resize(nodes);
  for (std::uint32_t n = 0; n < nodes; ++n) {
    sim::CourseNode& node = course.nodes[n];
    if (fits(points, 0x40 * nodes)) {
      const std::uint32_t at = points + 0x40 * n;
      node.point = {image.real(at), image.real(at + 4), image.real(at + 8), image.real(at + 12)};
      for (std::uint32_t k = 0; k < sim::kLanePoints; ++k) {
        for (std::uint32_t i = 0; i < 3; ++i) node.lanePoints[k].offset[i] = static_cast<std::int16_t>(image.half(at + 0x10 + 8 * k + 2 * i));
        node.lanePoints[k].flags = static_cast<std::int16_t>(image.half(at + 0x10 + 8 * k + 6));
      }
    }
    if (fits(segments, 0x28 * nodes)) {
      course.segments[n].lengthWord = static_cast<std::int32_t>(image.word(segments + 0x28 * n));
      course.segments[n].roadAngle = image.real(segments + 0x28 * n + 4);
    }
    if (fits(flags, 4 * nodes)) course.flags[n] = image.word(flags + 4 * n);
  }
  return course;
}

core::Vec4 vec4At(const CapturedImage& image, std::uint32_t at) { return {image.real(at), image.real(at + 4), image.real(at + 8), image.real(at + 12)}; }

}  // namespace

CarsEntryStep::CarsEntryStep(const sim::SoundData& real)
    : zero_(0), laidA_(kFillA), laidB_(kFillB), preA_(kFillA), preB_(kFillB), postA_(kFillA), postB_(kFillB), data_(std::make_unique<sim::SimData>()) {
  data_->sound = real;
}

CarsEntryStep::Outcome CarsEntryStep::step(const oracle_import::OracleSoundEntryState& entry, bool mutate) {
  Outcome outcome;
  if (!zero_.lay(entry) || !laidA_.lay(entry) || !laidB_.lay(entry) || !preA_.lay(entry) || !preB_.lay(entry) || !postA_.lay(entry) || !postB_.lay(entry)) {
    outcome.status = Status::OutsideMemory;
    return outcome;
  }
  std::vector<std::string> loaderErrors;
  auto state = v1::loadState(zero_.memory(), loaderErrors);
  if (!loaderErrors.empty()) outcome.loaderNote = loaderErrors.front();
  for (std::uint32_t car = 0; car < sim::kEngineCars; ++car) outcome.anyCar = outcome.anyCar || zero_.byte(v1::car_sound_memory::recordAt(car)) != 0;
  if (mutate && zero_.byte(v1::car_sound_memory::recordAt(0)) != 0) {
    std::uint32_t bits;
    std::memcpy(&bits, &state->playerSounds[0].position.x, 4);
    bits ^= 1;
    std::memcpy(&state->playerSounds[0].position.x, &bits, 4);
    outcome.mutated = true;
  }
  v1::storeState(*state, preA_.memory(), zero_.memory());  // the state as loaded, stored: what the store writes without the step's work
  v1::storeState(*state, preB_.memory(), zero_.memory());
  data_->course = courseOf(zero_);
  sim::CarSoundInput input;
  input.listener = {vec4At(zero_, kListenerPose), vec4At(zero_, kListenerDirection), vec4At(zero_, kListenerVelocity)};
  input.chaseCamera = zero_.word(kCameraMode) == 1;
  input.focalLength = zero_.real(kFocalLength);
  sim::Events events;
  try {
    sim::stepCarSoundTick(*state, *data_, input, events);
  } catch (const sim::SimFault& fault) {
    outcome.status = Status::Refused;
    outcome.refusal = fault.what();
    return outcome;
  }
  v1::storeState(*state, postA_.memory(), zero_.memory());
  v1::storeState(*state, postB_.memory(), zero_.memory());
  return outcome;
}

}  // namespace kamata::v4
