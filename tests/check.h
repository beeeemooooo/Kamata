#pragma once
// The check macro of the disc-free tests: report the failing line, count it, let the
// exit code say whether any check failed. A test file defines `int g_failures = 0;`.
#include <cstdio>

extern int g_failures;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                               \
    }                                                             \
  } while (0)
