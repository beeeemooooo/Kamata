#include "library_record.h"

namespace kamata::v1 {

// The C library's rand: the next state of the library's record is stored and its low 31 bits are returned in v0.
void thunk_2d5f40(Call& call) {
  core::LibraryRandomStream random = library_record::readRandom(call);
  const std::uint32_t value = random.value();
  library_record::writeRandom(call, random);
  call.setResult(static_cast<std::int32_t>(value));
}

}  // namespace kamata::v1
