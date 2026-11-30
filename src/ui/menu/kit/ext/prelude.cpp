#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace {

constexpr Site kHelpStripWithProfile = 0x24EFE4;   // word 4: the jal at 0x24EFDC plus 8
constexpr Site kHelpStrip = 0x24EFAC;   // word 2: the jal at 0x24EFA4 plus 8: the information line `0x250F28` (kit/info_line.cpp), which also clears the word `0x1E30844` a screen sets to show a new entry

}  // namespace

bool drawPrelude(MenuKit& kit) {
  switch (kit.word(word::kPrelude)) {
    case kPreludePicture:
      kit.picture();
      return true;
    case kPreludeHelpStrip:
      kit.infoLine(kHelpStrip, kit.word(word::kTextId));
      kit.picture();
      return true;
    case kPreludeProfile:
      kit.profileStrip();
      kit.picture();
      return true;
    case kPreludeProfileAndHelp:
      kit.profileStrip();
      kit.infoLine(kHelpStripWithProfile, kit.word(word::kTextId));
      kit.picture();
      return true;
    default:
      return true;   // no prelude
  }
}

}  // namespace kamata::ui::menu
