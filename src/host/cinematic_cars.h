#pragma once
// The opening cinematic's two cars (docs/behaviour/cinematic.md 3.8; register D877): the race's car draw with matrices from the shots' rigs. The set-up `0x23DF50` paints car 0 (model 8, number 8, red) and car 1 (model 4,
// number 15, blue) as a race's set-up paints a grid car; `0x23E870` copies a rig's ten bone matrices into the draw record, and this turns them into the frontend's `view::CarFacts` (`rig` frames, the car's light from where it
// stands in the city). The one place that knows the cinematic's cars in both forms (the frame's bones and the renderer's car facts).
#include <array>
#include <memory>

#include "assets/course_pack.h"
#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/render_assets_build.h"
#include "core/outcome.h"
#include "host/cinematic_car_light.h"
#include "view/cinematic_frame.h"
#include "view/view_facts.h"

namespace kamata::host {

class CinematicCars {
 public:
  // The two cars' requests for the renderer's assets: model, number and the four colours the set-up paints them with.
  static std::array<assets::RaceCarRequest, 2> requests();

  // Reads the light of the city's course key (the light file `0x22A7A0` loads in set-up case 2) and keeps the city's node table, which the light is looked up by.
  static core::Outcome<std::unique_ptr<CinematicCars>> make(assets::GameFiles& game, const assets::ExecutableImage& image, assets::CourseNodeTable nodes);

  // Sets `facts.carCount` and the two cars of `frame`'s picture (not visible when the shot does not draw them or the tick has no scene).
  void apply(const view::CinematicFrame& frame, view::ViewFacts& facts) const;

 private:
  explicit CinematicCars(std::unique_ptr<CinematicCarLight> light) : light_(std::move(light)) {}

  std::unique_ptr<CinematicCarLight> light_;
};

}  // namespace kamata::host
