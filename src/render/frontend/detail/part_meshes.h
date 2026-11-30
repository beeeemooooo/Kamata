#pragma once
// A part of the game's part builder (`0x222EB8`) as the scene holds it (internal to the frontend): the cars' parts and the course's props are one format, and one builder draws both
// (docs/formats/CAR_MODEL.md; docs/behaviour/course-draw-passes.md 9), so both are made here.
#include <vector>

#include "assets/geometry/car_part.h"
#include "core/outcome.h"
#include "render/frontend/detail/scene_builder.h"

namespace kamata::render::detail {

// The mesh of a part: its vertices (position, normal, colour, texture coordinate) and its triangles.
MeshId addPartMesh(SceneBuilder& builder, const assets::geometry::CarPart& part);

// Whether a block type carries a normal (docs/formats/CAR_MODEL.md 2: types 2 and 4 to 9).
bool hasNormal(std::uint8_t type);

// The draws of a part: one item per range, with the scene's texture of the range (`textures[r]`, `kNoTexture` for an untextured range), made as the car builder's `pass` draws it. The ranges of
// blocks of types 10 to 16 name the table colour they take (`MeshItem::tableType`). Fails for a block whose stream states a blend the renderer has no state for (`convertCarMaterial`, D103).
core::Outcome<MeshDraws> partDraws(SceneBuilder& builder, MeshId mesh, const assets::geometry::CarPart& part, const std::vector<TextureId>& textures, ModelPass pass);

// (The reflection passes set their own blend and never read the stream's, so `convertCarMaterial` cannot refuse a block here; the functions return an `Outcome` for the one signature the three draw builders share and for a future pass that does read the stream's blend.)
// The environment pass's draws of a part: the ranges of the blocks of types 6 to 9 (they carry the normals the reflection reads), untextured, lit as the base draw is; `pass` is the reflection pass the draw is made in
// (the body set's or the wheel set's of a car, or a scenery object's). Types 6 and 7 reflect the map's corner over a triangle with a vertex whose reflected direction points away, and still draw it (docs/behaviour/car-draw-passes.md 2.3).
core::Outcome<MeshDraws> environmentDraws(SceneBuilder& builder, MeshId mesh, const assets::geometry::CarPart& part, ModelPass pass);

// The same, added with the fixed alpha `strength` in place of the pass's `kWholeReflection` (`(Cs - 0) x strength / 128 + Cd`): a menu engine's part, whose part set record names its reflection's strength
// (`CarPart::reflectionStrength`, docs/formats/MENU_REFLECTION.md 2). No draws for a strength of 0 (the game draws those ranges adding nothing, so leaving them out gives the same picture).
core::Outcome<MeshDraws> environmentDrawsAtStrength(SceneBuilder& builder, MeshId mesh, const assets::geometry::CarPart& part, ModelPass pass, std::uint8_t strength);

// The turntable sweep's draws of a part (docs/behaviour/menus/status_report.md, "The turntable sweep"): the ranges of the blocks the menus' builder `0x2247C8` transforms (types 3 to 9), all in `material`.
MeshDraws sweepDraws(MeshId mesh, const assets::geometry::CarPart& part, MaterialId material);

}  // namespace kamata::render::detail
