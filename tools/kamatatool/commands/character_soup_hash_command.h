#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// character-soup-hash [<disc>] [--tick T] [--stride N]: poses the opening cinematic's character on every tick from the game's 360 to T that shows it and hashes the triangle soup the frame draws: for each draw its material and,
// for each index of its range, the vertex as the executor reads it (60 bytes: the world position, colour, uv, no normal). It is the proof that a change of how the vertices are made or stored draws the same triangles. The
// materials are stand-ins that keep which passes a part has. Exit 0, 2 for usage, the disc or a refusal.
int runCharacterSoupHash(std::span<const std::string_view> args);

}  // namespace kamata::tool
