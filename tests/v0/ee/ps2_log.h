// V0 execution layer: the generated code announces each function it enters with PS_LOG_ENTRY("sub_..."). The layer
// turns that into a hook the harness may set; with no hook set it costs a test.
#pragma once

namespace kamata::v0 {
// Set by a harness that wants the entries counted (V1 coverage). The argument is the function's name literal.
inline void (*g_function_entry_hook)(const char*) = nullptr;
}  // namespace kamata::v0

#define PS_LOG_ENTRY(name)                                                                           \
  do {                                                                                               \
    if (::kamata::v0::g_function_entry_hook) ::kamata::v0::g_function_entry_hook(name);              \
  } while (0)
