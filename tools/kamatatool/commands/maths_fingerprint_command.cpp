#include "commands/maths_fingerprint_command.h"

#include <cstdio>

#include "command.h"
#include "core/hash.h"
#include "core/maths_fingerprint.h"

namespace kamata::tool {

int runMathsFingerprint(std::span<const std::string_view> args) {
  if (!args.empty()) {
    std::fprintf(stderr, "usage: kamatatool maths-fingerprint\n");
    return kExitError;
  }
  std::printf("%s\n", core::toHex16(core::mathsFingerprint()).c_str());
  return kExitOk;
}

}  // namespace kamata::tool
