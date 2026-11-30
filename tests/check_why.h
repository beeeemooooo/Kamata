#pragma once
// `CHECK` that also prints `why` (a C string or a std::string: the error text of the call that was checked) when it fails, so that a failure seen once, under load, says what went wrong.
#include <string>

#include "check.h"

#define CHECK_WHY(cond, why)                                                                     \
  do {                                                                                           \
    if (!(cond)) {                                                                               \
      std::printf("FAIL %s:%d: %s (%s)\n", __FILE__, __LINE__, #cond, std::string(why).c_str()); \
      ++g_failures;                                                                              \
    }                                                                                            \
  } while (0)
