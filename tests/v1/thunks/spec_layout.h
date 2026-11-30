#pragma once
// Where the specifications of the cars are in the original's memory, in one place (docs/behaviour/setup-and-seed.md 6 and 12.4): the hub's pointer to the
// class table (a record every 0x114 bytes whose data starts 4 bytes in), the hub's list of the players' records (a pointer an entry, 32 bytes apart), the
// hub's pointer to the line-up table of the AI cars, and the parts of a specification that a car points at. Shared by the thunks of the car build, the
// V0 cases and the loader of sim_image.h.
#include <cstdint>

namespace kamata::v1::spec_layout {

inline constexpr std::uint32_t kHub = 0x1DBFCE0;
inline constexpr std::uint32_t kClassTablePointer = kHub + 0x37C, kLineUpTablePointer = kHub + 0x38C;
inline constexpr std::uint32_t kPlayerList = kHub + 0x1B4, kPlayerEntryStride = 32;
inline constexpr std::uint32_t kRecordStride = 0x114, kDataOffset = 4;  // a record every 0x114 bytes, its data 4 bytes in
inline constexpr std::uint32_t kHandlingInData = 0xD0, kEngineInData = 0x1C;  // the parts a car points at, from the start of the data
inline constexpr std::uint32_t kLineUpEntryBytes = 8;

}  // namespace kamata::v1::spec_layout
