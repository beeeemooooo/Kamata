#include "ui/cinematic/character_rig.h"

#include <bit>

#include "core/rotation.h"

namespace kamata::ui {
namespace {

constexpr float kPi = std::bit_cast<float>(0x40490FDBu);       // the game's word at 0x332FE8
constexpr float kTwoPi = std::bit_cast<float>(0x40C90FDBu);    // 0x332FEC
constexpr float kUnitsToTurns = std::bit_cast<float>(0x37800000u);   // 2^-16, the literal the decompiler prints as 1.5258789e-05

core::Mat4 rotationOf(const std::array<std::int16_t, 3>& angles) {
  using namespace core;
  return rotateRows(rotationX(characterAngle(angles[0])), rotateRows(rotationY(characterAngle(angles[1])), rotateRows(rotationZ(characterAngle(angles[2])), identity())));
}

}  // namespace

float characterAngle(std::int16_t raw) {
  const float v = static_cast<float>(static_cast<std::uint16_t>(raw));
  const float angle = (v + v) * kPi * kUnitsToTurns;
  return kPi < angle ? angle - kTwoPi : angle;
}

core::Mat4 characterPlacement(const core::Vec4& position) {
  return core::translated(rotationOf({0, 0, 0}), position);
}

std::vector<core::Mat4> evaluateBones(const CharacterSkeleton& skeleton, const CharacterFrame& frame, const core::Mat4& placement) {
  const std::size_t bones = skeleton.parent.size();
  if (skeleton.offsetFromTrack.size() != bones || skeleton.restOffset.size() != bones || skeleton.restPosition.size() != bones || frame.angles.size() != bones) return {};
  std::size_t flagged = 0;
  for (const std::uint8_t f : skeleton.offsetFromTrack) flagged += f != 0 ? 1 : 0;
  if (frame.offsets.size() != flagged) return {};
  std::vector<core::Mat4> world(bones);
  std::size_t next = 0;
  for (std::size_t i = 0; i < bones; ++i) {
    core::Vec4 offset = skeleton.restOffset[i];
    if (skeleton.offsetFromTrack[i] != 0) {
      const auto& o = frame.offsets[next++];
      offset = {o[0], o[1], o[2], o[3]};
    }
    const core::Mat4 local = core::translated(rotationOf(frame.angles[i]), offset);
    const std::int16_t parent = skeleton.parent[i];
    world[i] = parent < 0 ? local : core::rotateRows(world[static_cast<std::size_t>(parent)], local);
  }
  for (std::size_t i = 0; i < bones; ++i) {
    core::Mat4 m = world[i];
    const core::Vec4 rest = skeleton.restPosition[i];
    const core::Vec4 turned = core::transform(m, {rest.x, rest.y, rest.z, 0.0f});
    m.row[3].x = m.row[3].x - turned.x;
    m.row[3].y = m.row[3].y - turned.y;
    m.row[3].z = m.row[3].z - turned.z;
    world[i] = core::rotateRows(placement, m);
  }
  return world;
}

BoneMatrices composeBoneMatrices(const core::Mat4& skin, const core::Mat4& view, const core::Mat4& clip, const core::Mat4& lightBasis) {
  BoneMatrices out;
  out.environment = core::rotateRows(view, skin);
  out.position = core::rotateRows(clip, out.environment);
  out.light = core::rotateRows(lightBasis, skin);
  return out;
}

KeyClock startKeyClock(std::uint16_t firstCounter) { return {0, firstCounter}; }

KeyStep stepKeyClock(KeyClock& clock, std::span<const std::uint16_t> keys, std::uint16_t lastCounter, std::uint16_t firstCounter) {
  KeyStep step;
  if (keys.size() < 2) return step;
  const std::uint32_t index = clock.index < keys.size() - 1 ? clock.index : static_cast<std::uint32_t>(keys.size() - 2);
  const float previous = static_cast<float>(keys[index]), following = static_cast<float>(keys[index + 1]);
  step.frameA = index;
  step.frameB = index + 1;
  step.weightA = (following - static_cast<float>(clock.counter)) / (following - previous);
  clock.counter += 1;
  if (keys[index + 1] <= clock.counter) {
    clock.index = index + 1;
    if (clock.counter == lastCounter) {
      clock.index = 0;
      clock.counter = firstCounter;
    }
  }
  return step;
}

PhaseClock startPhaseClock() { return {}; }

bool stepPhaseClock(PhaseClock& clock, std::span<const std::int32_t, 16> table, std::uint32_t frame) {
  if (clock.state < 2) return true;
  if (clock.index > 6) return false;
  const std::int32_t now = static_cast<std::int32_t>(frame);
  if (table[clock.index] <= now) {
    clock.setA = static_cast<std::uint32_t>(table[clock.index + 8]);
    clock.index += 1;
    if (table[clock.index] < 0) {
      clock.setB = static_cast<std::uint32_t>(table[clock.index + 7]);
      clock.state = 1;
      clock.weightB = 0.0f;
    } else {
      clock.setB = static_cast<std::uint32_t>(table[clock.index + 8]);
      clock.state = 2;
    }
  }
  if (clock.index == 0) return false;
  const std::int32_t previous = table[clock.index - 1], following = table[clock.index];
  clock.weightB = static_cast<float>(now - previous) / static_cast<float>(following - previous);
  return true;
}

}  // namespace kamata::ui
