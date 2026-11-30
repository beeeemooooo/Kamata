#pragma once
// The main menu's silhouette in the host (the viewer `0x2360A0` / `0x2364F0`; docs/formats/MENU_FIGURE_PACK.md): the figure pack read from the user's disc (`assets::readMenuFigure`), the set-up's numbers read from
// the executable or cited by address, and each tick's pose: the request's words (`view::silhouette_word`) to the posed, projected triangles the layer builder draws (`render::menu::MenuFigureShape`), through the
// pure poser `ui::figureTriangles`. No SDL, no device.
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "core/outcome.h"
#include "render/menu/menu_figure.h"
#include "ui/cinematic/menu_figure.h"
#include "assets/menu/menu_figure.h"
#include "view/menu_calls.h"
#include "view/menu_scene_kinds.h"

namespace kamata::host {

// What the set-up `0x2360A0` writes for a motion (its cases 0x236164 to 0x23627C): the character's world position (work + 0x1990, after the two scalings) and the figure's colour (the halved FOGCOL bytes).
struct MenuFigureMotion {
  core::Vec4 position{};
  std::uint32_t colour = 0;   // red | green << 8 | blue << 16
};

class MenuFigure {
 public:
  static constexpr std::size_t kMotions = assets::kMenuFigureMotions;
  static_assert(kMotions == view::silhouette_word::kMotions, "the pack's motions are the viewer's");

  // Reads the pack (`MenuSceneRelease::figureEntry`) and the set-up's floats. Fails, saying what, when either does not read.
  static core::Outcome<std::unique_ptr<MenuFigure>> read(assets::GameFiles& game, const assets::ExecutableImage& image);

  // Each motion's frame count (the kit's `KitTables::silhouetteFrames`).
  const std::array<std::uint32_t, kMotions>& frames() const { return frames_; }
  const MenuFigureMotion& motion(std::size_t m) const { return motions_[m]; }

  // The figure of `frame`'s `Silhouette` request: null when the frame has none, or its words name a motion or frame the pack does not hold. The last shape is kept and given again for the same words (a tick
  // is built at least twice: the anchors' build and the picture's). Not thread-safe.
  const render::menu::MenuFigureShape* shape(const view::MenuCallFrame& frame);
  // The same for the words themselves (the motion, frame and ticks).
  const render::menu::MenuFigureShape* shape(std::uint32_t motion, std::uint32_t frame, std::uint32_t ticks);

 private:
  MenuFigure() = default;

  ui::FigureModel model_;
  std::array<std::vector<std::array<std::int16_t, 3>>, kMotions> angles_;
  std::array<std::vector<std::array<float, 4>>, kMotions> offsets_;
  std::array<std::uint32_t, kMotions> frames_{};
  std::uint32_t bones_ = 0, entries_ = 0;
  std::array<MenuFigureMotion, kMotions> motions_{};
  std::vector<ui::CinematicCameraRow> rows_;
  float xScale_ = 0.0f, yScale_ = 0.0f;
  struct Key {
    std::uint32_t motion, frame, row;
    bool operator==(const Key&) const = default;
  };
  std::optional<Key> shown_;
  render::menu::MenuFigureShape shape_;
  std::vector<ui::FigureTriangle> triangles_;
  std::vector<core::Vec4> scratch_;
};

}  // namespace kamata::host
