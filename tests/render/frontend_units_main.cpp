// The renderer's frontend (src/render/frontend), CPU only, disc-free: the suites of one test executable (tests/suite_runner.h). Each was its own test until the review of 2026-11-24.
#include "suite_runner.h"

int g_failures = 0;

int runLayer2dUnit();
int runFrameUnit();
int runSceneUnit();
int runDepthOfFieldUnit();
int runColourGradeUnit();
int runCinematicLayerUnit();
int runCinematicCardDrawUnit();
int runLogoBuildUnit();
int runLogoModelUnit();
int runTitleBuildUnit();
int runLoadingBuildUnit();
int runLampUnit();
int runPropPartsUnit();
int runSceneryDrawsUnit();
int runCarFramesUnit();

int main() {
  static const kamata::tests::Suite kSuites[] = {
      {"layer2d_unit", runLayer2dUnit},
      {"frame_unit", runFrameUnit},
      {"scene_unit", runSceneUnit},
      {"depth_of_field_unit", runDepthOfFieldUnit},
      {"colour_grade_unit", runColourGradeUnit},
      {"cinematic_layer_unit", runCinematicLayerUnit},
      {"cinematic_card_draw_unit", runCinematicCardDrawUnit},
      {"logo_build_unit", runLogoBuildUnit},
      {"logo_model_unit", runLogoModelUnit},
      {"title_build_unit", runTitleBuildUnit},
      {"loading_build_unit", runLoadingBuildUnit},
      {"lamp_unit", runLampUnit},
      {"prop_parts_unit", runPropPartsUnit},
      {"scenery_draws_unit", runSceneryDrawsUnit},
      {"car_frames_unit", runCarFramesUnit},
  };
  return kamata::tests::runSuites(kSuites);
}
