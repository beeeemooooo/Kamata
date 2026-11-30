#pragma once
// Where the draw selection's words are in the original's memory, and the direction from that memory to the selection's inputs (docs/behaviour/draw-select.md). Test code only:
// `src` knows none of these addresses. The memory is anything with `read32` of a guest address (the V0's `GuestMem`, the lockstep's image of the oracle's RAM). Every address is
// observed in the generated functions' listings (the comments name the function that uses it) and checked against the stock traces by `select_lockstep`.
#include <cstdint>
#include <cstring>

#include "sim/draw_select_step.h"

namespace kamata::v4::select_memory {

inline constexpr std::uint32_t kGlobalPointer = 0x33A670;

// The hub, the world and the cars (0x218968, 0x213A30).
inline constexpr std::uint32_t kPlayerList = 0x1DBFD18, kComputerList = 0x1DBFD20, kComputerCount = 0x1DBFD90, kGameMode = 0x1DC0140;
inline constexpr std::uint32_t kCameraMode = 0x1DC0B14, kLookBackPose = 0x1DC0B2C, kRaceMode = 0x1DBFCE0, kCourseGroup = 0x1DBFCE0 + 0x18, kCourseSub = 0x1DBFCE0 + 0x1C, kPlayerCount = 0x1DBFD8C, kSilence = 0x1DC0BD8;
inline constexpr std::uint32_t kIntroNode = 0x1D691B8;   // the node the flyover's camera function keeps (0x241BB8 answers it)
inline constexpr std::uint32_t kCarPool = 0x1DB2AB0, kCarStride = 0xEE0, kCarNode = 0x1BC, kCarParticlesWord = 0xD7C;   // +0xD7E is the high half of the word at +0xD7C
// What 0x22AC88 reads of a car (the blend `carFraction` +0x1D0 and the lateral `acrossOverWidth` +0x1D4) and writes (its tint +0x460), and the two matrices it leaves for the draw.
inline constexpr std::uint32_t kCarFraction = 0x1D0, kCarAcross = 0x1D4, kCarTint = 0x460, kLightDirections = 0x1DE0EB0, kLightColours = 0x1DE0D60;

// The camera block's heading (0x1DE0E14: the angles' y lane) and the words of the course and the view that 0x21D850 reads (gp - 0x592C, gp - 0x58C8, gp - 0x5898).
inline constexpr std::uint32_t kViewCount = 0x1DC0B68, kHeading = 0x1DE0E14, kNodeCount = 0x334D44, kNodeShift = 0x334DA8, kDetail = 0x334DD8;

// The fog 0x21EAE0 sets: the two distance words, the colour (four integers, and its copy) and the course word it reads (gp - 0x58CC, the key that 0x21EA38 maps to a row).
inline constexpr std::uint32_t kFogNear = 0x334D7C, kFogFar = 0x334D9C, kFogColour = 0x1DE0880, kFogColourCopy = 0x1DE0890, kFogCourseKey = 0x334DA4;

// The visible block list 0x21D0B0 writes: the count, the near count, then one word a block number.
inline constexpr std::uint32_t kVisibleCount = 0x1DE08A0, kVisibleNear = 0x1DE08A4, kVisibleBlocks = 0x1DE08A8;

// The data words 0x21AE80 reads.
inline constexpr std::uint32_t kFullTurn = kGlobalPointer - 0x7928, kOctantTurn = kGlobalPointer - 0x7924;

template <class Memory>
float readFloat(const Memory& memory, std::uint32_t address) {
  const std::uint32_t bits = memory.read32(address);
  float value;
  std::memcpy(&value, &bits, sizeof value);
  return value;
}

template <class Memory>
void writeFloat(Memory& memory, std::uint32_t address, float value) {
  std::uint32_t bits;
  std::memcpy(&bits, &value, sizeof bits);
  memory.write32(address, bits);
}

// The pool index of the car at a guest address, or -1 for none or an address that is no car of the pool.
inline std::int32_t poolIndexOfAddress(std::uint32_t address) {
  if (address < kCarPool || (address - kCarPool) % kCarStride != 0 || (address - kCarPool) / kCarStride >= static_cast<std::uint32_t>(sim::kMaxRaceCars)) return -1;
  return static_cast<std::int32_t>((address - kCarPool) / kCarStride);
}

// The permission word of the car in pool slot `index` (+0xD7E, the high half of the word at +0xD7C).
template <class Memory>
std::uint16_t particlesAllowed(const Memory& memory, std::int32_t index) {
  return static_cast<std::uint16_t>(memory.read32(kCarPool + kCarStride * static_cast<std::uint32_t>(index) + kCarParticlesWord) >> 16);
}

// The inputs of the selection as the original's memory holds them at the end of a tick. The viewer is `kPlayerList[0]`; a viewer that is no car of the pool makes `viewer` -1.
template <class Memory>
sim::DrawSelectInput readInput(const Memory& memory) {
  sim::DrawSelectInput in;
  // The two-player race with its second view on (the view count word 2): the selection the end of the tick holds is view 1's pass (draw target 3): its viewer is `playerList[1]`, the other player comes first
  // among the cars handed over and the layout id (`kDetail`) is 3 (docs/behaviour/view.md 10).
  const bool second = memory.read32(kRaceMode) == 6 && memory.read32(kViewCount) == 2;
  const std::uint32_t viewerCar = memory.read32(kPlayerList + (second ? 4u : 0u));
  in.particles.viewer = poolIndexOfAddress(viewerCar);
  in.viewerNode = in.particles.viewer >= 0 ? static_cast<std::int32_t>(memory.read32(viewerCar + kCarNode)) : 0;
  in.nodeCount = static_cast<std::int32_t>(memory.read32(kNodeCount));
  in.heading = readFloat(memory, kHeading);
  in.detail = static_cast<std::int32_t>(memory.read32(kDetail));
  in.particles.gameMode = static_cast<std::int32_t>(memory.read32(kGameMode));
  in.particles.cameraMode = static_cast<std::int32_t>(memory.read32(kCameraMode));
  in.particles.lookBackPose = memory.read32(kLookBackPose) != 0;
  std::int32_t others = 0;
  if (second) in.particles.others[static_cast<std::size_t>(others++)] = poolIndexOfAddress(memory.read32(kPlayerList));
  const std::int32_t computers = static_cast<std::int32_t>(memory.read32(kComputerCount));
  for (std::int32_t i = 0; i < computers && others < sim::kMaxRaceCars; ++i)
    in.particles.others[static_cast<std::size_t>(others++)] = poolIndexOfAddress(memory.read32(kComputerList + 4 * static_cast<std::uint32_t>(i)));
  in.particles.otherCount = others;
  return in;
}

}  // namespace kamata::v4::select_memory
