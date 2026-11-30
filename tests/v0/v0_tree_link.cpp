// Link check: the whole func_2045E8 update tree, compiled from Fukami's
// generated sources under Kamata's execution layer, resolves from its root.
// The root is referenced, not called: running it needs a loaded game.
#include <cstdio>

#include "ps2_runtime_macros.h"
#include "v0_provenance.h"

void sub_002045E8_0x2045e8(uint8_t* rdram, R5900Context* ctx, PS2Runtime* runtime);

int main(int argc, char**) {
  std::printf("%s", kamata::v0::kProvenance);
  RecompiledFunction root = &sub_002045E8_0x2045e8;
  // argc is 1 in every run; the call is kept reachable so the linker keeps the tree.
  if (argc > 1000) {
    static R5900Context ctx;
    static PS2Runtime rt;
    root(nullptr, &ctx, &rt);
  }
  std::printf("update tree linked from sub_002045E8 (not run)\n");
  return 0;
}
