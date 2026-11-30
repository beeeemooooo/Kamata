// The Namco logo as the flow's screen (src/host/logo_flow_screen.h) over made-up data (no byte of the game is in it): it is stepped once a tick by the mode machine, runs the game's 333 ticks (5 waiting,
// 141 build-up, 122 and 62 of the settled picture and its fade, 3 of the ending: docs/behaviour/logo-screen.md 6) and is done on the last; Start does nothing in it (D486) and it draws no random number
// (D485), so the library's random state leaves it as it entered; while it is in front the machine's mode is the logo's and the frame is the last tick's.
#include <cstdint>
#include <cstdio>
#include <optional>
#include <variant>

#include "check.h"
#include "host/flow_lead.h"

using namespace kamata;

int g_failures = 0;

namespace {

load::LogoData logoOf() {
  load::LogoData d;
  for (int i = 0; i < 12; ++i) d.file.points.push_back({static_cast<std::uint8_t>(10 + i), 3500 + 40 * i, 1700 + 4 * i, static_cast<std::uint8_t>(i % assets::kLogoPointGroups)});
  d.words.anchorY = 32736.0f;
  d.words.expansion = 1.4f;
  d.words.partStartAngle = -0.785398f;
  d.words.partSweepAngle = -1.570796f;
  d.words.letterX = {197, 238, 289, 338, 382};
  d.words.letterY = 201;
  return d;
}

}  // namespace

int main() {
  // The title's words are four sprites with growing delays: the title is not stepped here.
  const load::LogoData logoData = logoOf();
  assets::TitleWords titleWords;
  titleWords.spriteDelay = {180, 210, 240, 300};
  host::FlowLead flowLead({.logoData = logoData, .titleWords = titleWords, .libraryRandom = 0x1234});
  flow::Flow& modes = flowLead.modes;
  host::LeadIn& lead = flowLead.lead;
  const auto logoFrame = [&lead]() -> const view::LogoFrame* {
    const std::optional<host::ScreenPicture> picture = lead.picture();
    const view::LogoFrame* const* logo = picture.has_value() ? std::get_if<const view::LogoFrame*>(&*picture) : nullptr;
    return logo != nullptr ? *logo : nullptr;
  };
  CHECK(logoFrame() != nullptr && logoFrame()->phase == view::LogoPhase::Waiting);   // before the first tick: a frame that draws nothing
  std::uint64_t ticks = 0;
  while (modes.mode() == flow::Mode::Logo && ticks < 400) {
    lead.step(std::nullopt);
    ++ticks;
    if (ticks == 6) CHECK(logoFrame() != nullptr && logoFrame()->phase == view::LogoPhase::BuildUp);
    if (ticks == 150) CHECK(logoFrame()->phase == view::LogoPhase::Settled);
  }
  CHECK(ticks == 333 && modes.mode() == flow::Mode::Title && logoFrame() == nullptr);
  // The title is in front now, and its picture is the title's (before its first tick, a frame that draws nothing).
  const std::optional<host::ScreenPicture> titlePicture = lead.picture();
  CHECK(titlePicture.has_value() && std::holds_alternative<const view::TitleFrame*>(*titlePicture) && !std::get<const view::TitleFrame*>(*titlePicture)->drawn);
  CHECK(modes.libraryRandom() == 0x1234);   // the logo draws no random number

  // Start held from the first tick does not shorten it.
  host::FlowLead held({.logoData = logoData, .titleWords = titleWords, .libraryRandom = 1});
  flow::Flow& heldModes = held.modes;
  std::uint64_t heldTicks = 0;
  while (heldModes.mode() == flow::Mode::Logo && heldTicks < 400) {
    heldModes.step({true});
    ++heldTicks;
  }
  CHECK(heldTicks == 333);
  if (g_failures != 0) {
    std::printf("host_logo_flow_unit: %d checks failed\n", g_failures);
    return 1;
  }
  std::printf("host_logo_flow_unit: ok\n");
  return 0;
}
