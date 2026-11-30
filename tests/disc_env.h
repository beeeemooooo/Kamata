#pragma once
// Where the owner's disc is, for the disc tests: KAMATA_DISC_FOLDER, else KAMATA_DISC_CHD; null when neither is set (the test then exits 77, skipped, never passed).
#include <cstdlib>

namespace kamata::tests {

inline const char* discFromEnvironment() {
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4996)   // getenv: the tests read the environment once
#endif
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  return folder != nullptr ? folder : std::getenv("KAMATA_DISC_CHD");
#ifdef _MSC_VER
#pragma warning(pop)
#endif
}

}  // namespace kamata::tests
