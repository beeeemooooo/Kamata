#pragma once
// What a windowed run does when the display under its window changes (K10 B6, docs/behaviour/render-present.md 5a; register D2001): the policy, with no window and no device.
//
// SDL's display events (the window on another display, a new mode or refresh, a new scale) are noted as they come. They arrive in bursts (a mode change is several), and the compositor's timing
// of the new display is not trustworthy on the very next picture, so the change is applied once `kSettlePictures` pictures have gone by with no further event. Applying it is: read the
// compositor's timing again, choose the pacing again from the options (`presenterSetupFor`: the same function the run's start uses) and hand the presenter the whole new configuration
// (`SwapchainPresenter::rearm`: the refresh check starts afresh, a fallback the old display forced is forgotten).
#include <cstdint>
#include <string>

#include "core/outcome.h"
#include "host/display_event.h"
#include "host/pacing_choice.h"
#include "render/present/swapchain_presenter.h"

namespace kamata::host {

class DisplayChangeWatch {
 public:
  // Pictures with no new event before a change is applied.
  static constexpr std::uint64_t kSettlePictures = 3;

  // An event, seen while the loop was at picture number `pictures`.
  void note(DisplayEvent event, std::uint64_t pictures);
  // Whether a noted change has settled by picture number `pictures`.
  bool due(std::uint64_t pictures) const { return pending_ && pictures >= lastEventPicture_ + kSettlePictures; }
  // Takes the settled change: the events it was made of (a bit each, `1 << DisplayEvent`), and the watch is empty again. 0 when nothing is due.
  std::uint32_t take(std::uint64_t pictures);
  bool pending() const { return pending_; }

 private:
  bool pending_ = false;
  std::uint32_t events_ = 0;
  std::uint64_t lastEventPicture_ = 0;
};

// The words of the events a `take` returned, for the run's report ("moved to another display, mode changed").
std::string describeDisplayEvents(std::uint32_t events);

// The pacing the run starts with and the presenter's whole configuration for it: `choosePacingFor` over the request and what the compositor says, and how that is presented. The run's start and a display
// change both make it, so a re-armed presenter is configured exactly as a new one would be. `displayLatency` is the options' (`RaceOptions::displayLatency`).
struct PresenterSetup {
  PacingChoice choice;
  render::SwapchainPresenterConfig config;
};
core::Outcome<PresenterSetup> presenterSetupFor(const PacingRequest& request, const CompositorTiming& compositor, std::uint32_t displayLatency);

// What a settled change comes to: nothing yet (`None`: events pending or none), a refusal that keeps the pacing in force (`Kept`, the events consumed) or a set-up to install (`Apply`, with `setup`). `report`
// is the line the run prints. A window with no pixels does not call it (its events stay pending until it has some).
struct DisplayRearm {
  enum class Kind : std::uint8_t { None, Kept, Apply };
  Kind kind = Kind::None;
  PresenterSetup setup;
  std::string report;
};
DisplayRearm settleDisplayChange(DisplayChangeWatch& watch, std::uint64_t pictures, const PacingRequest& request, const CompositorTiming& compositor, std::uint32_t displayLatency);

}  // namespace kamata::host
