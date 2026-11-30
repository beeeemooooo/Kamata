#include <bit>

#include "core/square_root.h"
#include "library_record.h"
#include "thunk.h"

namespace kamata::v1 {

// checkedSquareRoot(f12), the game's `sqrtf`; the result is returned in f0. The maths library's mode is the word at 0x00331628, the
// double it returns for a domain error the one at 0x00330E20, and errno is the first word of the library record (library_record.h).
void thunk_2cbc88(Call& call) {
  const std::uint64_t errorBits = static_cast<std::uint64_t>(call.readU32(0x330E20)) | static_cast<std::uint64_t>(call.readU32(0x330E24)) << 32;
  const core::CheckedRoot root = core::checkedSquareRoot(call.floatRegister(12), static_cast<core::MathLibraryMode>(call.readS32(0x331628)), std::bit_cast<double>(errorBits));
  if (root.errorCode != 0) call.writeU32(call.readU32(library_record::kPointer) + library_record::kErrno, static_cast<std::uint32_t>(root.errorCode));
  call.setFloatRegister(0, root.value);
}

}  // namespace kamata::v1
