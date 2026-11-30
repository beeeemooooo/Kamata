#pragma once
// The results' award scene (K8, docs/status/k8/results-scenes.md): one award model turning under a camera that rises, drawn by four results pages with the same code over their own constants: the Grand Prix
// standings' points page (`0x26B030`, the class's trophy), the Duel's winner page (`0x26D358` state 0xC), the Eat It page (`0x272620` state 0xD) and the 99 Trial page (`0x270C78` state 0xD). Each page sets the
// camera block 0x1DE0E10 (the eye at (0, -18, rise + back) turned by the block's angle 0, behind z -2000), the lights (`0x25A8C0`, `0x2668F0`, `0x220E10`, `0x220ED0`: library calls the oracle does not log) and calls
// `0x266E00(scale, place, angles, 0)` with the model loaded into slot 0 (`0x1E30728`). The calls are requests for the menus' 3D painter (`CarCamera` and `ResultsTrophy`), which the walks do not compare.
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::award {

// A page's constants: `table` is the executable's six floats in a row (the camera's distance, one degree, the turn's rate, pi, two pi, the model's scale), `model` the award model in the garage's numbering
// (resource entry 0x280 plus twice it), `y` the model's height.
struct SceneLook {
  std::uint32_t table = 0;
  std::int32_t model = 0;
  float y = 0.0f;
};

// The model's angle about y after `ticks`: ticks degrees over the rate, brought down to at most pi by whole turns (the game's loop; the executable's two pi is never 0).
float turnOf(MenuKit& kit, const SceneLook& look, int ticks);

// The camera (`rise` the page's gauge, read before by the caller: its call is logged at the caller's place) and the model turned by `yaw`.
void drawScene(MenuKit& kit, const SceneLook& look, float rise, float yaw, Site cameraSite, Site modelSite);

// The fade from black of a page's first 90 ticks (`t` the page's counter): `0x21E968(0, 0, 0, (90 - t) * 0x7F / 90)` at `site` while t is under 90 (an integer divide: t below 90 is positive there).
void drawFade(MenuKit& kit, Site site, int t);

// The sites of a page's tail, in the order its calls are made.
struct PageTailSites {
  Site colourSave, gauge, colourFade, colour, box, colourRestore, send, rise, camera, model;
};

// A page's own numbers in the tail: the box's gauge starts at `t - boxFrom`, the camera rises by `riseBy` over 120 ticks, the model turns `t + turnFrom` degrees over the page's rate.
struct PageTailNumbers {
  int boxFrom = 0;
  int riseBy = 0;
  int turnFrom = 0;
};

// The tail the Grand Prix points page, the Duel's winner page and the 99 Trial's page share (`t` the page's counter as the tail reads it): colour 0xFB saved, faded in by an eased gauge (60 ticks, from
// `t - boxFrom`), the box `0x252CC0(0x10C, 0xA8, 0xBE, 0, 0, colour)` drawn in it, the colour restored, packet 0 sent, the camera's rise read (`0x78 - t` over 0xF0) and the scene drawn. The counter's step,
// where a page makes one, is the caller's (it is no call, so its place among these does not show). Eat It's page has no box and reads the rise first: it draws its own (results_eat_it.cpp).
void drawPageTail(MenuKit& kit, const SceneLook& look, const PageTailSites& sites, const PageTailNumbers& numbers, int t);

}  // namespace kamata::ui::menu::kit::ext::award
