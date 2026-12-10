// rhi/metal/metal_errors.h -- the refusals every file of the Metal backend uses (K13 phase 2). No Metal type: the three are rhi::Error with a fixed code.
#pragma once

namespace kamata::rhi::metal {

// Refuses `what` with kUnsupportedAdapter, the code GPU tests skip for ("<what>: not yet on Metal (K13 phase 2)").
[[noreturn]] void unsupported(const char *what);
// Refuses `what` with kUnsupportedAdapter for good: the Mac has no ray tracing.
[[noreturn]] void noRayTracing(const char *what);
// A call the caller got wrong (an index past a set, a range past a buffer): kLimitExceeded, "<call>: <why>".
[[noreturn]] void misuse(const char *call, const char *why);

} // namespace kamata::rhi::metal
