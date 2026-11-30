// What the generated camera functions need to link and a V0 case never reaches. 0x2CB4C8 is the arctangent of the free camera of mode 4 (K6): Fukami's generated body is a call
// into its host maths, which this execution layer does not have, and the oracle's overlay body drags in more of its maths than the camera needs. A case that reached it would
// be a bug of the case, so the stub counts a violation, which the harness fails.
#include <cstdint>

#include "ps2_runtime.h"

void sub_002CB4C8_0x2cb4c8(std::uint8_t*, R5900Context*, PS2Runtime* runtime) { runtime->violation("0x2CB4C8 reached: the free camera of mode 4 is not run by the camera's V0"); }

// 0x2225B0, 0x22C358 and 0x22C730: the generated file of 0x201028 holds the function that follows it (0x2014F0, a pad wait loop) and links to its callees. A case never reaches them.
void sub_002225B0_0x2225b0(std::uint8_t*, R5900Context*, PS2Runtime* runtime) { runtime->violation("0x2225B0 reached: the pad wait after 0x201028 is not run by the camera's V0"); }
void sub_0022C358_0x22c358(std::uint8_t*, R5900Context*, PS2Runtime* runtime) { runtime->violation("0x22C358 reached: the pad wait after 0x201028 is not run by the camera's V0"); }
void sub_0022C730_0x22c730(std::uint8_t*, R5900Context*, PS2Runtime* runtime) { runtime->violation("0x22C730 reached: the pad wait after 0x201028 is not run by the camera's V0"); }
