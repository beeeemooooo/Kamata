#pragma once
// The constants of the game's code that a release row names by their instructions (`CodeConstant`, code_constant.h): read off the instructions themselves, so that an executable whose code differs is refused
// rather than given a stored value. Shared by the readers that need such values (the new-record initialiser, the ending's texture words).
#include <cstdint>
#include <string>

#include "assets/code_constant.h"
#include "assets/executable_image.h"

namespace kamata::assets {

// Reads through `reader`. The first instruction that is not what the form needs is remembered (`error`), and every read returns 0 after it: a reader reads all its constants and checks once.
class CodeConstants {
 public:
  explicit CodeConstants(ImageReader& reader) : reader_(reader) {}

  // The immediate of the instruction at `at.first` (`addiu`: sign-extended, `ori`: zero-extended) when `at.second` is 0, or the 32 bits a `lui` at `at.first` and the `ori` at `at.second` build.
  std::int32_t read(const CodeConstant& at);
  // The 64 bits six instructions build 16 at a time, from a `lui` at `at.first` to the last `ori` at `at.second` (20 bytes on): `lui`, `ori`, `dsll 16`, `ori`, `dsll 16`, `ori`, all on the `lui`'s register.
  std::uint64_t readWide(const CodeConstant& at);
  const std::string& error() const { return error_; }

 private:
  template <class T>
  T refuse(std::uint32_t address, const char* wanted);
  ImageReader& reader_;
  std::string error_;
};

}  // namespace kamata::assets
