#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// frame-census <disc> [course]: the distinct draw states of a course's passes 0 and 1 and its sky, which the renderer's pipeline set must cover.
int runFrameCensus(std::span<const std::string_view> args);

}  // namespace kamata::tool
