#pragma once
// What lights a car of the opening cinematic (docs/behaviour/cinematic.md 3.8): `0x23E870` takes the place of the rig's first bone, `0x20DFE8` finds the city's node nearest it, and the race's light of a car (`0x22AC88`,
// `sim::carLight`) over the light file of the set-up's course key (case 2, `0x22A7A0(6)`) picks the car's light matrices from it. The simulation's light and the city's node table stay inside; the matrices come out.
#include <memory>

#include "assets/course_pack.h"
#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "core/outcome.h"
#include "core/vec4.h"

namespace kamata::host {

// The two matrices a car is lit with (`sim::CarLight`): the directions (transposed at the load: column i is light i's) and the colours (row i is light i's colour, row 3 the ambient).
struct CarLightMatrices {
  core::Mat4 directions;
  core::Mat4 colours;
};

class CinematicCarLight {
 public:
  // Reads the light file of the cinematic's course key and keeps the city's node table (the node count of the two must agree).
  static core::Outcome<std::unique_ptr<CinematicCarLight>> make(assets::GameFiles& game, const assets::ExecutableImage& image, assets::CourseNodeTable nodes);
  ~CinematicCarLight();

  // The light of a car whose world place (the rig's bone 0, in the game's units) is (x, z). `sim::CityCarLight` does the search, the place and the light (D895, D973);
  // this class loads its data.
  CarLightMatrices at(float x, float z) const;

 private:
  struct Impl;
  explicit CinematicCarLight(std::unique_ptr<Impl> impl);
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::host
