#pragma once
// The cinematic character's shadow (docs/formats/CINEMATIC.md 7.8, D852): the game's `0x230FF8` builds a set of bone matrices for the shadow record (a second part set, section 1 of the pack, one skinned part of 16 skin
// groups) from the character's own bones, and `0x22D748` draws that part through the position program (`0x22FBF8`: the four-bone skinned position program of `character_skin.h`). The matrices flatten the character along the
// light's direction onto a plane under it (`0x2CAB10`'s planar branch), so the shadow is the shadow record's part skinned by the character's animation and then squashed: no new vertex program, only these matrices.
#include <span>
#include <vector>

#include "core/rotation.h"
#include "core/vec4.h"

namespace kamata::ui {

// `0x2CAB10`'s planar branch for the plane `(0, planeScale, 0) . p = -1` and the light direction `light`: the matrix that moves a point along `light` onto the plane. `planeScale` is one over the character's height above
// the ground (the record's `+0x1994`, after the shot's placement has been scaled).
core::Mat4 shadowFlattening(float planeScale, const core::Vec4& light);

// `0x230FF8`: for each of the character's skin matrices the shadow bone's matrices, skin x flattening x view x clip (the game's +0xA0 of the shadow record's bones: what `skinPositions` takes with the clip space result).
// `light` is the table's first direction as `0x22D008` stores it (`0x1E2CFE0`: x negated), `placementY` the record's `+0x1994`.
std::vector<core::Mat4> shadowPositionMatrices(std::span<const core::Mat4> skins, float placementY, const core::Vec4& light, const core::Mat4& view, const core::Mat4& clip);

}  // namespace kamata::ui
