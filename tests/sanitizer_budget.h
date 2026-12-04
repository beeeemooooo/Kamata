// What a test may leave out when it is built with AddressSanitizer (test cleanup 2026-12-04). A race under ASan runs 5 to 10 times slower, and the sanitiser looks for memory errors,
// not for the end-of-race hashes and tick counts that msvc-release and clangcl-release pin. A heavy test therefore runs a shorter stretch when `kSanitized` is true, skips only the
// assertions that need the full length, keeps every path that exercises different code (the finish, the results, the replay, a retry, a quit, a change of stage), and says so with
// `announceShortForm`. What the other presets assert does not change.
#pragma once

#include <cstdio>

namespace kamata::test {

// MSVC's /fsanitize=address defines __SANITIZE_ADDRESS__ (cmake/KamataCompilerRules.cmake); clang-cl would answer the feature test.
#if defined(__SANITIZE_ADDRESS__)
inline constexpr bool kSanitized = true;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
inline constexpr bool kSanitized = true;
#else
inline constexpr bool kSanitized = false;
#endif
#else
inline constexpr bool kSanitized = false;
#endif

// `full` when the test runs as in the other presets, `shortened` under ASan.
template <typename T>
constexpr T forSanitized(T full, T shortened) {
  return kSanitized ? shortened : full;
}

// One line of the test's output that says the ASan short form ran, and what it left out.
inline void announceShortForm(const char* test, const char* what) {
  if (kSanitized) std::printf("%s: ASan short form: %s\n", test, what);
}

}  // namespace kamata::test
