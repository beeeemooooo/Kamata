#include "core/atan.h"
#include "library_record.h"
#include "thunk.h"

namespace kamata::v1 {

// core::arctangent2(y = f12, x = f13, mode), the C library's atan2f as the game calls it; the result is returned in f0. The library's mode is the word at
// 0x00331628 and errno is the first word of the library record (library_record.h), as for thunk_2cbc88.cpp.
void thunk_2cbb60(Call& call) {
  const core::CheckedAngle angle = core::arctangent2(call.floatRegister(12), call.floatRegister(13), static_cast<core::MathLibraryMode>(call.readS32(0x331628)));
  if (angle.errorCode != 0) call.writeU32(call.readU32(library_record::kPointer) + library_record::kErrno, static_cast<std::uint32_t>(angle.errorCode));
  call.setFloatRegister(0, angle.value);
}

}  // namespace kamata::v1
