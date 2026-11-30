#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// course-assets-survey <disc> [--threads N] [--expect key=value]...: for every course of a disc (a CHD or a folder) lifts what the
// course side of the renderer reads beyond the blocks: its visibility lists, the texture of its redraw batches, its props file, and the
// textures its draws name. The textures are read from a memory the course's texture chain composed, twice (on a memory filled with
// zeros and on one filled with 0xFF), and the check is that every texel some draw samples, at every mip level, and every palette entry
// reads the same on both: a byte no chain wrote would differ. Each --expect names a figure (the summary at the end of the output lists
// them, with their values) and fails the run when it differs. Exit 0 all well, 1 a problem or an unmet expectation, 2 usage or a disc
// that cannot be opened.
int runCourseAssetsSurvey(std::span<const std::string_view> args);

}  // namespace kamata::tool
