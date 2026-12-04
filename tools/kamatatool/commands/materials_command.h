#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// materials signals <disc> [--course N | --all] [--out file.tsv] [--threads N]: RT plan piece M0. For a course (or every course) of the disc, prepares the scene and classifies each course texture by the
// game's own signals (render::classifyScene: sky meshes, glass redraws, billboard trees, glares and blinking strips, the environment pass, cut-out alpha, additive blends). Prints a TSV (course, key,
// class, rule, confidence, alpha) of every key, settled or left, to `--out` or the output, then a summary of keys settled and left per course, per class and per rule. Textures of the cars and
// scenery objects have no course key: their settled counts are summarised only. Exit 0, 2 usage or a disc that cannot be read.
int runMaterials(std::span<const std::string_view> args);

}  // namespace kamata::tool
