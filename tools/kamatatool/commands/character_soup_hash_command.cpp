#include "commands/character_soup_hash_command.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "command.h"
#include "commands/character_loader.h"
#include "core/hash.h"
#include "host/cinematic_character.h"
#include "render/frontend/character_geometry.h"
#include "render/frontend/scene.h"

namespace kamata::tool {

int runCharacterSoupHash(std::span<const std::string_view> args) {
  std::string disc;
  std::uint32_t last = 3515, stride = 1;
  if (const char* env = std::getenv("KAMATA_DISC_FOLDER")) disc = env;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--tick" && i + 1 < args.size()) last = static_cast<std::uint32_t>(std::atoi(std::string(args[++i]).c_str()));
    else if (args[i] == "--stride" && i + 1 < args.size()) stride = static_cast<std::uint32_t>(std::max(1, std::atoi(std::string(args[++i]).c_str())));
    else if (!args[i].empty() && args[i][0] != '-') disc = std::string(args[i]);
    else disc.clear();
  }
  if (disc.empty()) {
    std::fputs("usage: kamatatool character-soup-hash [<disc>] [--tick T] [--stride N]   (the disc defaults to $KAMATA_DISC_FOLDER)\n", stderr);
    return kExitError;
  }
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  auto loaded = loadCharacter(*game.value);
  if (!loaded.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", loaded.error.c_str());
    return kExitError;
  }
  LoadedCharacter& load = loaded.value;
  const std::uint32_t slotCount = load.materials.geometry->slotCount;
  auto made = host::CinematicCharacterPoser::make(std::move(load.character), std::move(load.draw), load.materials);   // (the CPU's path: this tool hashes the table)
  if (!made.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", made.error.c_str());
    return kExitError;
  }
  std::vector<std::uint32_t> ticks;
  const std::vector<view::CinematicFrame> frames = characterFrames(load.plan, last, stride, ticks);
  std::uint64_t hash = core::kFnvOffset, vertices = 0, draws = 0;
  render::CharacterTick frame;
  std::vector<render::CharacterVertexGpu> bySlot(slotCount);
  for (std::size_t n = 0; n < frames.size(); ++n) {
    const std::uint32_t tick = ticks[n];
    if (const core::Status s = made.value->pose(frames[n], frame, host::CharacterSkinning::Cpu); !s.ok()) {
      std::fprintf(stderr, "kamatatool: tick %u: %s\n", tick, s.error.c_str());
      return kExitError;
    }
    hash = core::fnv1a64(&tick, sizeof tick, hash);
    std::size_t at = 0;   // the table's entries are by slot range, one after the other
    for (const render::CharacterSlotRange& range : frame.written) {
      for (std::uint32_t i = 0; i < range.count; ++i) bySlot[range.first + i] = frame.table[at++];
    }
    for (const render::CharacterDraw& d : frame.draws) {
      const std::uint32_t material = static_cast<std::uint32_t>(d.material);
      hash = core::fnv1a64(&material, sizeof material, hash);
      for (std::uint32_t k = d.firstIndex; k < d.firstIndex + d.indexCount; ++k) {
        const render::SceneVertex& row = load.mesh.vertices[load.mesh.indices[k]];
        const render::SceneVertex vertex = render::expandCharacterRow(row, bySlot[render::characterSlotOf(row)]);
        hash = core::fnv1a64(&vertex, sizeof vertex, hash);
        ++vertices;
      }
      ++draws;
    }
  }
  std::printf("character-soup-hash: %zu ticks, %llu draws, %llu de-indexed vertices, hash %s\n", frames.size(), static_cast<unsigned long long>(draws), static_cast<unsigned long long>(vertices), core::toHex16(hash).c_str());
  return kExitOk;
}

}  // namespace kamata::tool
