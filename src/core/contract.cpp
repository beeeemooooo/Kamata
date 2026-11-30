#include "core/contract.h"

#include <cstdio>
#include <cstdlib>

namespace kamata::core {

void contractViolation(const char* what) {
  std::fprintf(stderr, "contract violated: %s\n", what);
  std::fflush(stderr);
  std::abort();
}

}  // namespace kamata::core
