#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// rt-split <disc> [--group G] [--out file.tsv]: RT plan piece L1, the measurements behind the go/no-go of the load-time bake. For each course group of the disc, lifts its variants (sub 0 day, 1 evening,
// 2 night where the game has them) and (1) says whether a variant shares its geometry with the group's first one (blocks, passes, vertex and index counts, positions bit for bit, draw ranges and their
// textures); (2) where it does, the ratio of the variant's vertex colour to the first variant's, per texture: how many vertices lie within 10 % of their texture's median ratio; (3) the vertex colours'
// spread within a texture in each variant (the tint-from-colour fallback); (4) course normals: area-weighted vertex normals over welded positions, split at a crease angle of 30 and 45 degrees: how many
// positions split, how many faces are degenerate, how much of the area faces up. Prints text; `--out` also writes a TSV of the per-texture ratios. Exit 0, 2 usage or a disc that cannot be read.
int runRtSplit(std::span<const std::string_view> args);

}  // namespace kamata::tool
