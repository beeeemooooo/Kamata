#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// character-skin-check [<disc>] [--tick T] [--stride N] [--adapter all|name] [--debug]: skins the opening cinematic's character on the GPU (the skin pass) for every tick from the game's 360 to T that shows it (every Nth
// with --stride) and for the start-up check's own frames, and compares every float of the table with the CPU's (`host::live::compareCharacterTick`), on every adapter or the named one. Prints, for each adapter, the
// floats compared, those that differ (the first of them) and the skin pass's GPU time. Exit 0 when every adapter's results are bit for bit the CPU's, 1 when not, 2 for usage or the disc, 77 when no adapter could run the pass (a test's skip). The check the
// Steam Deck is run with (docs/BASELINES.md, K8 character skinning on the GPU).
int runCharacterSkinCheck(std::span<const std::string_view> args);

}  // namespace kamata::tool
