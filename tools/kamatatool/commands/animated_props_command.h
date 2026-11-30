#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// animated-props-survey <disc> [--threads N] [--expect key=value]...: for every course of a disc (a CHD or a folder) with the props file's 24 texture chains, makes what the chains change in the course's texture
// pages and palettes (`assets::makeCourseTextureVariants`, docs/formats/COURSE_MODEL.md 9) and prints, per course, the keys each of the two patches changes (and both), the pages, palettes and runs kept and the
// bytes they hold, whether the two defaults played over the course chain change its memory, and (first course) where each patch changes each page. Each --expect names a figure of the summary. Exit 0 all well,
// 1 a problem or an unmet expectation, 2 usage or a disc that cannot be opened.
int runAnimatedPropsSurvey(std::span<const std::string_view> args);

}  // namespace kamata::tool
