#pragma once
// The game's ending (K8, docs/status/k8/ending.md, docs/behaviour/flow.md 6.4): the flow's `Mode::Ending` in a `--menus` run. The Grand Prix runner leaves the menus with `Exit` 1 (the attract list's handler
// 0x60003) when the career passed its last class; this screen then steps the set-up (registry row `ending_setup`, `0x237D78`) until it writes 0x60004, and the staff roll (`ending_credits`, `0x237ED8`) until it
// writes the menus' 0x50001, each tick over the menus' own state, record, services and sound (`MenuFlowScreen::stepHandler`). Then it is done and the flow goes back to the menus, which go on in the runner's
// state 0x11 (the menus' resources again, the status report).
//
// The menus are made after the flow (the menus' entry attaches them): until `attach`, a step ends at once (the flow's edge then leads back to the menus). The picture is the handler's frame through the menus' own
// layer conversion (`MenuLayers`). A part no one ported, an exit word the host does not know or a registry without the two rows is said once and ends the ending.
#include <cstdint>
#include <optional>
#include <set>
#include <string>

#include "flow/screen.h"
#include "host/screen_picture.h"

namespace kamata::host {

class MenuFlowScreen;
class MenuLayers;

class GameEnding final : public flow::Screen, public ScreenPictureSource {
 public:
  explicit GameEnding(bool quiet = false);
  void attach(MenuFlowScreen* menus, MenuLayers* layers);

  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override;
  flow::ScreenExit exit() const override { return flow::ScreenExit::Next; }
  ScreenPicture picture() const override;

  std::uint32_t handler() const { return handler_; }   // the attract list's handler being stepped: 0x60003 or 0x60004

 private:
  void note(const std::string& line);
  flow::ScreenStatus abandon(const std::string& why);

  MenuFlowScreen* menus_ = nullptr;
  MenuLayers* layers_ = nullptr;
  bool quiet_ = false;
  std::optional<std::size_t> setupRow_, creditsRow_;
  std::uint32_t handler_ = 0;
  bool started_ = false;
  std::uint64_t lastTick_ = 0;
  MenuScenePicture picture_;
  std::set<std::string> noted_;
};

}  // namespace kamata::host
