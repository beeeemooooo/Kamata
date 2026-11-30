#pragma once
// Several disc-free test files in one executable (the test review of 2026-11-24, local/test-review-2026-11-24.md 3.2: fewer
// processes, the same checks). Each file's former main() is a suite function `int run<Name>Unit()`; the executable's runner file
// defines g_failures (check.h) and its main() hands the suites to runSuites. g_failures is set to zero before each suite, so a suite
// reads its own failures as it did when it was a program; the exit code is non-zero when any suite failed a check or returned
// non-zero. A suite's name is the ctest name it had before the merge, so a failure still names the old test.
#include <cstddef>
#include <cstdio>

#include "check.h"

namespace kamata::tests {

struct Suite {
  const char* name;
  int (*run)();
};

template <std::size_t N>
int runSuites(const Suite (&suites)[N]) {
  int failed = 0;
  for (const Suite& suite : suites) {
    g_failures = 0;
    const int code = suite.run();
    if (code != 0 || g_failures != 0) {
      std::printf("suite %s FAILED (exit %d, %d check(s) failed)\n", suite.name, code, g_failures);
      ++failed;
    }
  }
  if (failed != 0) {
    std::printf("%d of %zu suites failed\n", failed, N);
    return 1;
  }
  std::printf("all %zu suites passed\n", N);
  return 0;
}

}  // namespace kamata::tests
