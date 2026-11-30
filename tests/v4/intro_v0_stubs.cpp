// What the generated shot function needs to link and a V0 case never reaches: 0x2429D0 adds the depth of field's record (and the shake) of a shot of kind 2 or 3, F5 and F6; the cases run the
// kinds 0 and 1 only. A case that reached it would be a bug of the case, so the stub counts a violation, which the harness fails.
#include <cstdint>

#include "ps2_runtime.h"

void sub_002429D0_0x2429d0(std::uint8_t*, R5900Context*, PS2Runtime* runtime) { runtime->violation("0x2429D0 reached: the depth of field's record is not run by the flyover camera's V0"); }
