#include "load/car_model_load.h"

#include <string>

#include "core/byte_io.h"
#include "core/float_bits.h"

namespace kamata::load {
namespace {

constexpr std::size_t kMeasuresOffsetAt = 4, kMeasuresBytes = 0x70;  // the record runs to the travel's second float at +0x6C

float floatAt(std::span<const std::uint8_t> record, std::size_t offset) {
  core::ByteReader reader(record.subspan(offset, 4));
  return core::bitsToFloat(reader.u32());
}

core::Vec4 vectorAt(std::span<const std::uint8_t> record, std::size_t offset) {
  return {floatAt(record, offset), floatAt(record, offset + 4), floatAt(record, offset + 8), floatAt(record, offset + 12)};
}

}  // namespace

core::Outcome<sim::CarModel> loadCarModel(std::span<const std::uint8_t> bodyFile) {
  using Result = core::Outcome<sim::CarModel>;
  if (bodyFile.size() < kMeasuresOffsetAt + 4) return Result::failure("a car body file of " + std::to_string(bodyFile.size()) + " bytes has no header");
  core::ByteReader header(bodyFile.subspan(kMeasuresOffsetAt, 4));
  const std::uint32_t at = header.u32();
  if (at > bodyFile.size() || bodyFile.size() - at < kMeasuresBytes) {
    return Result::failure("the car's measures at offset " + std::to_string(at) + " do not lie inside the file of " + std::to_string(bodyFile.size()) + " bytes");
  }
  const std::span<const std::uint8_t> record = bodyFile.subspan(at, kMeasuresBytes);
  sim::CarModel model{};
  model.sideFirst = floatAt(record, 0x0);
  model.sideSecond = floatAt(record, 0x4);
  model.roofHeight = floatAt(record, 0x8);
  model.cornerHeight = floatAt(record, 0xC);
  model.reachRear = floatAt(record, 0x10);
  model.reachFront = floatAt(record, 0x14);
  for (std::size_t i = 0; i < 4; ++i) model.anchors[i] = vectorAt(record, 0x20 + 0x10 * i);
  model.liftFront = floatAt(record, 0x60);
  model.liftRear = floatAt(record, 0x64);
  model.travelFirst = floatAt(record, 0x68);
  model.travelSecond = floatAt(record, 0x6C);
  return Result::success(model);
}

}  // namespace kamata::load
