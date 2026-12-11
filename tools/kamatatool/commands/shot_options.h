#pragma once
// What the commands that draw one field of a screen on the GPU and write it as a PNG share (logo-draw, title-draw): their options, the output they draw into and the writing of the picture.
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "core/outcome.h"
#include "render/execute/scene_parts.h"
#include "rhi/gpu.h"

namespace kamata::tool {

struct ShotOptions {
  std::string disc, out, adapter;
  std::uint32_t field = 0, from = 0;         // the field asked for, and the first field drawn (the field itself when `--from` is not given)
  std::uint32_t width = 597, height = 448;   // the oracle's frames
  bool debug = true;
};

// `<disc> --field N --out <file.png> [--from F] [--size WxH] [--adapter name] [--no-debug]`. False for anything else, a missing disc, field or file, or a first field after the field.
// `fieldFlag` names the flag that carries the field: `--field`, or `--counter` for the loading screen's.
bool parseShotOptions(std::span<const std::string_view> args, ShotOptions& options, std::string_view fieldFlag = "--field");

// A count option's value: true for a whole number from `least` to `most`, written to `value`; false (nothing written) for anything else.
bool parseCount(std::string_view text, std::uint32_t least, std::uint32_t most, std::uint32_t& value);

// "A-B" (two whole numbers, A not after B), as `--ticks` of demo-draw and `--fields` of title-draw take it: true, with the two written; false (nothing written) for anything else.
bool parseRange(std::string_view text, std::uint32_t& first, std::uint32_t& last);

// The file of field or tick `n` of a series: `--out`'s stem (a trailing .png dropped), a dash, the number in 6 digits, ".png" (host/picture_series.h, as `--shot-range` names its pictures).
std::string seriesFile(const std::string& out, std::uint32_t n);

// The scene pass's command lists of a shot (`FrameRecorder::setSceneParts`, as the window's `--scene-parts` and `--scene-part-weight`): one list unless asked.
struct SceneChoice {
  std::uint32_t parts = 1;                                    // `--scene-parts N`, 0 to 8
  std::uint32_t minWeight = render::kMinWeightPerPart;        // `--scene-part-weight N`, 1 to 100000
};
enum class SceneOptionRead { NotOne, Taken, Refused };
// Reads `args[i]` when it is `--scene-parts` or `--scene-part-weight` with its value (then `i` is left on the value): Taken, or Refused for a missing or out-of-range value; NotOne for any other argument.
SceneOptionRead readSceneOption(std::span<const std::string_view> args, std::size_t& i, SceneChoice& choice);
inline constexpr const char* kSceneOptionsUsage =
    "  --scene-parts N records the scene pass in at most N command lists (the window's default is 3; here one list unless asked), --scene-part-weight N is the least weight of a part; the picture is the same\n";

// Reads `args[i]` when it is `--dev-car-split` with `on` or `off` (then `i` is left on the value), the window's developer's switch (`rhi::DeviceOptions::carSplit`): Taken, or Refused for a missing or other value;
// NotOne for any other argument. Not given, the backend's default.
SceneOptionRead readCarSplit(std::span<const std::string_view> args, std::size_t& i, std::optional<bool>& carSplit);
inline constexpr const char* kCarSplitUsage = "  --dev-car-split on|off: the car bodies' solid runs drawn split by triangle (by default on for Metal, off for Direct3D 12)\n";

// The RGBA8 texture of the options' size a shot is drawn into.
rhi::TextureDesc shotOutputDesc(const ShotOptions& options, const char* name);

// Reads `output` back and writes it to the options' file. Returns the hash of its pixels.
core::Outcome<std::uint64_t> writeShot(rhi::Device& gpu, rhi::Texture& output, const ShotOptions& options);

}  // namespace kamata::tool
