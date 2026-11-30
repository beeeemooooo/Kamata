#include "load/pad_data_load.h"

#include <cstdio>
#include <string>
#include <utility>

namespace kamata::load {
namespace {

constexpr std::uint32_t kPressureRows = 0x2E27C8, kSteeringRows = 0x2E27E0, kWheelUpper = 0x2E27F8, kWheelLower = 0x2E2810, kPatternPointers = 0x2E2688;
constexpr std::uint32_t kStepBytes = 4;
constexpr std::uint32_t kMaxPatternSteps = 16;  // the longest pattern of the game has five

std::string hex(std::uint32_t address) {
  char text[16];
  std::snprintf(text, sizeof text, "0x%X", address);
  return text;
}

sim::AxisRange range(assets::ImageReader& reader, std::uint32_t at) { return {reader.s32(at), reader.s32(at + 4)}; }

// The steps of a pattern up to and including the one with a negative duration.
core::Outcome<std::vector<sim::VibrationStep>> loadPattern(assets::ImageReader& reader, std::uint32_t at) {
  using Result = core::Outcome<std::vector<sim::VibrationStep>>;
  std::vector<sim::VibrationStep> steps;
  for (std::uint32_t i = 0; i < kMaxPatternSteps; ++i) {
    const std::uint32_t step = at + kStepBytes * i;
    steps.push_back({static_cast<std::int8_t>(reader.u8(step)), static_cast<std::int8_t>(reader.u8(step + 1)), static_cast<std::int16_t>(reader.u16(step + 2))});
    if (const core::Status status = reader.status(); !status.ok()) return Result::failure(status.error);
    if (steps.back().duration < 0) return Result::success(std::move(steps));
  }
  return Result::failure("the vibration pattern at " + hex(at) + " has no end within " + std::to_string(kMaxPatternSteps) + " steps");
}

}  // namespace

core::Outcome<sim::PadData> loadPadData(const assets::ExecutableImage& image) {
  using Result = core::Outcome<sim::PadData>;
  assets::ImageReader reader(image);
  sim::PadData data;
  for (std::uint32_t i = 0; i < data.pressure.size(); ++i) data.pressure[i] = range(reader, kPressureRows + 8 * i);
  for (std::uint32_t i = 0; i < data.steering.size(); ++i) data.steering[i] = range(reader, kSteeringRows + 8 * i);
  for (std::uint32_t i = 0; i < data.wheelUpper.size(); ++i) data.wheelUpper[i] = reader.s32(kWheelUpper + 4 * i);
  for (std::uint32_t i = 0; i < data.wheelLower.size(); ++i) data.wheelLower[i] = reader.s32(kWheelLower + 4 * i);
  for (std::uint32_t mode = 0; mode < data.vibration.size(); ++mode) {
    const std::uint32_t pattern = reader.u32(kPatternPointers + 4 * mode);
    if (const core::Status status = reader.status(); !status.ok()) return Result::failure(status.error);
    auto steps = loadPattern(reader, pattern);
    if (!steps.ok()) return Result::failure(steps.error);
    data.vibration[mode] = std::move(steps.value);
  }
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure(status.error);
  return Result::success(std::move(data));
}

}  // namespace kamata::load
