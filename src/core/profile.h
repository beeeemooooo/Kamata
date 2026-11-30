#pragma once
// CPU zones for the profiler (K3 plan 4, R4): `KAMATA_ZONE("name")` times the rest of the enclosing scope as a Tracy zone, `KAMATA_FRAME()` marks the end of a picture. In a build
// without Tracy (every preset but msvc-profile) both are nothing, so the zones cost no code. `name` is a string literal. The GPU's zones are the RHI's scopes (rhi/gpu.h).
//
// A target that uses the macros links `kamata_profile`, which carries the Tracy client and the definition in the profile build and is empty elsewhere.
#ifdef KAMATA_TRACY
#include <tracy/Tracy.hpp>
#define KAMATA_ZONE(name) ZoneScopedN(name)
#define KAMATA_FRAME() FrameMark
#else
#define KAMATA_ZONE(name) static_cast<void>(0)
#define KAMATA_FRAME() static_cast<void>(0)
#endif
