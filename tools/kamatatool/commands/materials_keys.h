#pragma once
// How the `materials` commands print a texture: its key, its alpha and the evidence M0's rules saw (shared by `materials signals` and `materials sheets`).
#include <string>

#include "assets/geometry/texture_key.h"
#include "render/frontend/material_signals.h"

namespace kamata::tool {

// A key as the table names it: every field of the texture key, so that no two keys print alike.
std::string keyName(const assets::geometry::TextureKey& key);

const char* alphaName(render::AlphaProfile alpha);

// The draws that name a texture and which rules they fired, "uses=7;billboard_tree=3": the rules that applied, so that a conflict or a cut confidence can be read.
std::string evidenceText(const render::TextureEvidence& evidence);

}  // namespace kamata::tool
