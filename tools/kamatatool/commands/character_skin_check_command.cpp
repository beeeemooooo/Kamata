#include "commands/character_skin_check_command.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "command.h"
#include "commands/character_loader.h"
#include "host/cinematic_character.h"
#include "host/character_skin_data.h"
#include "host/live/character_skin_check.h"
#include "render/execute/character_skin_pass.h"
#include "render/frontend/character_geometry.h"
#include "render/pass_names.h"
#include "rhi/error.h"

namespace kamata::tool {
namespace {

}  // namespace

int runCharacterSkinCheck(std::span<const std::string_view> args) {
  std::string disc, adapterOption = "all";
  std::uint32_t last = 3515, stride = 1;
  bool debug = false;
  if (const char* env = std::getenv("KAMATA_DISC_FOLDER")) disc = env;
  bool usage = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--tick" && i + 1 < args.size()) last = static_cast<std::uint32_t>(std::atoi(std::string(args[++i]).c_str()));
    else if (args[i] == "--stride" && i + 1 < args.size()) stride = static_cast<std::uint32_t>(std::max(1, std::atoi(std::string(args[++i]).c_str())));
    else if (args[i] == "--adapter" && i + 1 < args.size()) adapterOption = std::string(args[++i]);
    else if (args[i] == "--debug") debug = true;
    else if (!args[i].empty() && args[i][0] != '-') disc = std::string(args[i]);
    else usage = true;
  }
  if (usage || disc.empty()) {
    std::fputs("usage: kamatatool character-skin-check [<disc>] [--tick T] [--stride N] [--adapter all|name] [--debug]   (the disc defaults to $KAMATA_DISC_FOLDER)\n", stderr);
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
  const render::SceneCharacterGeometry& geometry = *load.materials.geometry;
  // The GPU's data as the scene's load makes it (before the poser takes the parts); a character the GPU may not skin is a difference here, not a skip: the disc's must be skinnable.
  host::CharacterSkinSource source = host::makeCharacterSkinSource(load.character, geometry);
  if (source.data == nullptr) {
    std::printf("%s\n", source.error.c_str());
    return kExitDiffers;
  }
  auto made = host::CinematicCharacterPoser::make(std::move(load.character), std::move(load.draw), load.materials);
  if (!made.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", made.error.c_str());
    return kExitError;
  }
  host::CinematicCharacterPoser& poser = *made.value;

  // The ticks that show the character (the frames are made once: the screen is stepped from the game's tick 360).
  std::vector<std::uint32_t> labels;
  std::vector<view::CinematicFrame> frames = characterFrames(load.plan, last, stride, labels);
  for (const view::CinematicFrame& f : host::live::characterSkinCheckFrames()) {   // and the start-up check's own frames, last
    frames.push_back(f);
    labels.push_back(0);
  }

  std::vector<std::string> adapters;
  if (adapterOption == "all") {
    for (std::size_t i = 0; i < rhi::Device::adapters().size(); ++i) adapters.push_back(std::to_string(i));
  } else {
    adapters.push_back(adapterOption);
  }
  bool allExact = true;
  int ran = 0;
  for (const std::string& adapter : adapters) {
    try {
      rhi::DeviceOptions options;
      options.adapter = adapter;
      options.debug = debug;
      options.passTimings = true;   // the timings below are read from the scopes
      const auto device = rhi::Device::create(rhi::builtBackend(), options);
      render::CharacterSkinData data = *source.data;   // the pass takes its data: each adapter gets a copy
      render::CharacterSkinPass pass(*device, std::move(data), 1);
      host::live::CharacterSkinComparison comparison;
      std::vector<double> microseconds;
      for (std::size_t i = 0; i < frames.size(); ++i) {
        if (const core::Status s = host::live::compareCharacterTick(poser, geometry, pass, frames[i], labels[i], comparison); !s.ok()) {
          std::fprintf(stderr, "kamatatool: tick %u: %s\n", labels[i], s.error.c_str());
          return kExitError;
        }
        std::vector<rhi::ScopeTime> times;
        device->takeScopeTimes(times);
        for (const rhi::ScopeTime& t : times) {
          if (t.name != nullptr && std::strcmp(t.name, render::kSkinPassName) == 0) microseconds.push_back(static_cast<double>(t.ns) / 1000.0);
        }
      }
      std::sort(microseconds.begin(), microseconds.end());
      std::printf("%s: %zu ticks, %llu floats compared, %llu differ%s%s; skin pass median %.0f us, max %.0f us\n", device->adapterName().c_str(), frames.size(), static_cast<unsigned long long>(comparison.floats),
                  static_cast<unsigned long long>(comparison.differing), comparison.first.empty() ? "" : ", first: ", comparison.first.c_str(), microseconds.empty() ? 0.0 : microseconds[microseconds.size() / 2],
                  microseconds.empty() ? 0.0 : microseconds.back());
      allExact = allExact && comparison.exact();
      ++ran;
    } catch (const rhi::Error& e) {
      std::fprintf(stderr, "kamatatool: adapter %s: %s\n", adapter.c_str(), e.what());   // (an adapter that cannot run the renderer is skipped: it is not a difference)
    }
  }
  if (ran == 0) {
    std::fputs("kamatatool: no adapter could run the skin pass\n", stderr);
    return 77;   // (a test's skip)
  }
  return allExact ? kExitOk : kExitDiffers;
}

}  // namespace kamata::tool
