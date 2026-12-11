// rhi/metal/metal_errors.mm -- the refusals every file of the Metal backend uses (metal_errors.h). K13 phase 2. Written fresh for Kamata.
#include "rhi/metal/metal_errors.h"

#include <cstdio>

#include "rhi/error.h"

namespace kamata::rhi::metal {

[[noreturn]] void unsupported(const char *what)
{
    char message[200];
    std::snprintf(message, sizeof message, "%s: not yet on Metal (K13 phase 2)", what);
    fail(kUnsupportedAdapter, message, __FILE__, __LINE__);
}

[[noreturn]] void noRayTracing(const char *what)
{
    char message[200];
    std::snprintf(message, sizeof message, "%s: the Mac has no ray tracing (owner's decision, 2026-12-07)", what);
    fail(kUnsupportedAdapter, message, __FILE__, __LINE__);
}

[[noreturn]] void misuse(const char *call, const char *why)
{
    char message[200];
    std::snprintf(message, sizeof message, "%s: %s", call, why);
    fail(kLimitExceeded, message, __FILE__, __LINE__);
}

} // namespace kamata::rhi::metal
