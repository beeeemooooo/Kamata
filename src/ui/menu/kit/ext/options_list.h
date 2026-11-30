#pragma once
// The options' sliding list (`0x290B98(item)`, docs/behaviour/menus/options_menu.md): the seven option labels that the options menu (screen 05) and each of its pages (06 to 0B) draw every tick. On a page the item
// of the page stays in its row with the header lines and its arrows, the other labels slide away to the left and fade out; on the menu they slide back in. Ported from the decompile, proved by walk W2.
// Shared by the options' screens (05 and the pages 06 to 0B): a kit addition of K8 U4 under `kit/ext`, as the other screen-shared helpers (request docs/status/k8/requests/u4-kit-host-additions.md).
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::options {

// The executable's addresses the list reads (the labels themselves are the user's: a table of 7 strings, 16 bytes apart).
inline constexpr std::uint32_t kLabelTable = 0x30C1E8;
inline constexpr std::uint32_t kLabelStride = 0x10;
inline constexpr std::uint32_t kHeaderText = 0x3342F8;   // the screen's title, formatted into the shared buffer
inline constexpr int kItemCount = 7;
inline constexpr int kRowStep = 0x2C;
inline constexpr int kFirstRowY = 0x26;

// The colour of a label: the two controller items are dimmed when their pad is not connected (the pad record's word at +0x10 is below 1).
int labelColour(const MenuPads& pads, int item);

// `0x290B98(item)`: steps the list's slide counter (the block's word `0x1E3081C`) and draws. `callSite` is the return address of the caller's call: the function ends with a tail call of the packet writer `0x258350`.
void slidingList(MenuKit& kit, int item, Site callSite);

}  // namespace kamata::ui::menu::options
