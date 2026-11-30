#pragma once
// `sim::DrawData` from the disc (docs/behaviour/draw-select.md): the course's visibility lists, which `assets` lifted from the course's model file (the host has them in
// `assets::RenderAssets`, or `load::DiscGame::viewData` lifts them), and the words of the executable's data section the selection reads, each at the address the game's code reads it.
// The loader reads no file.
#include "assets/executable_image.h"
#include "assets/geometry/course_visibility.h"
#include "core/outcome.h"
#include "sim/draw_data.h"

namespace kamata::load {

// Fails, naming the address, if a word is not in the bytes the executable's file holds, and when the lists do not tile whole sections of eight octants.
core::Outcome<sim::DrawData> loadDrawData(const assets::geometry::CourseVisibility& visibility, const assets::ExecutableImage& image);

// The words of the executable the billboards' colour weight reads (0x21B348, docs/behaviour/course-draw-passes.md 8.2): the turns and the course's angle that key `courseKey` picks (0x21B708).
// Fails, naming the address, if a word is not in the bytes the executable's file holds.
core::Outcome<sim::BillboardTint> loadBillboardTint(const assets::ExecutableImage& image, std::uint32_t courseKey);

}  // namespace kamata::load
