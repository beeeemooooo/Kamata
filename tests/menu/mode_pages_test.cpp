// The mode pages' helpers over made-up data: course pictures (the dark band, cross-fade, time-of-day, wash, tiles) and course type page (control and draw).
#include <cstdio>
#include <memory>

#include "check.h"
#include "ui/menu/kit/ext/course_pictures.h"
#include "ui/menu/kit/ext/course_type_page.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/machine/menu_machine.h"

int g_failures = 0;

namespace {

using namespace kamata::ui::menu;
using kamata::view::MenuPrimitive;

class Fake : public MenuServices {
 public:
  std::int32_t sound(Site site, SoundFn fn, std::span<const std::int32_t> args) override {
    last = {site, fn, args.empty() ? 0 : args[0]};
    ++count;
    return 0;
  }
  std::uint32_t random(Site) override { return 0; }
  struct Last {
    Site site = 0;
    SoundFn fn = SoundFn::Cue;
    std::int32_t first = 0;
  } last;
  int count = 0;
};

struct Rig {
  Fake services;
  KitTables tables;
  CallRecorder recorder;
  kamata::career::Record record{};
  kamata::view::MenuCallFrame frame;
  MenuState state;
  MenuPads pads;
  MenuContext context{frame, services, tables, recorder, record};
  Rig() {
    tables.gaugeDivisor = 1000.0f;   // made up, like the table
    for (std::size_t i = 0; i < tables.gauge.size(); ++i) tables.gauge[i] = static_cast<std::int32_t>(i) * 10;   // made up: a straight line
  }
  MenuKit kit() { return MenuKit(state, pads, context); }
};

}  // namespace

int main() {
  // Test coursePictures helper
  {
    Rig r;
    MenuKit k = r.kit();
    kamata::ui::menu::kit::ext::coursePictures(k, 3, -1, 3, -1, 1);
    
    int gradientLineCount = 0;
    int fillCount = 0;
    for (const auto& call : r.frame.calls) {
      if (call.primitive == MenuPrimitive::GradientLine) ++gradientLineCount;
      if (call.primitive == MenuPrimitive::Fill) ++fillCount;
    }
    
    CHECK(gradientLineCount == 112);
    CHECK(fillCount == 1);
  }

  // Test coursePictures helper with tiles enabled
  {
    Rig r1; // First rig for reference
    MenuKit k1 = r1.kit();
    kamata::ui::menu::kit::ext::coursePictures(k1, 3, -1, 3, -1, 1);
    
    int spriteCount1 = 0;
    for (const auto& call : r1.frame.calls) {
      if (call.primitive == MenuPrimitive::Sprite) ++spriteCount1;
    }
    
    Rig r2; // Second rig with tiles enabled
    MenuKit k2 = r2.kit();
    kamata::ui::menu::kit::ext::coursePictures(k2, 3, -1, 3, -1, 0);
    
    int spriteCount2 = 0;
    for (const auto& call : r2.frame.calls) {
      if (call.primitive == MenuPrimitive::Sprite) ++spriteCount2;
    }
    
    CHECK(spriteCount2 == spriteCount1 + 80);
  }

  // Test courseTypeControl helper
  {
    Rig r;
    MenuKit k = r.kit();
    kamata::ui::menu::kit::ext::courseTypeControl(k, 2);
    
    bool hasFadeInStep = false;
    bool hasHintSet = false;
    for (const auto& call : r.frame.calls) {
      if (call.primitive == MenuPrimitive::FadeInStep) hasFadeInStep = true;
      if (call.primitive == MenuPrimitive::HintSet) hasHintSet = true;
    }
    
    CHECK(hasFadeInStep);
    CHECK(hasHintSet);
    
    // Check that kSubMode is still 0 or 1 afterwards
    CHECK(r.state.block[word::kSubMode] == 0 || r.state.block[word::kSubMode] == 1);
  }

  if (g_failures == 0) std::printf("mode pages: ok\n");
  return g_failures == 0 ? 0 : 1;
}
