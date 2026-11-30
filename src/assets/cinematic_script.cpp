#include "assets/cinematic_script.h"

#include <string>

namespace kamata::assets {
namespace {

constexpr std::uint32_t kMaxWords = 1024;  // the disc's script is 151 words; a stream that does not end within this is not one

bool takesArgument(CinematicOp op) { return op != CinematicOp::Wait && op != CinematicOp::End; }

}  // namespace

core::Outcome<CinematicScript> readCinematicScript(const ExecutableImage& image, const ReleaseInfo& release) {
  using Result = core::Outcome<CinematicScript>;
  ImageReader reader(image);
  CinematicScript script;
  std::uint32_t at = release.cinematic.script;
  for (std::uint32_t words = 0; words < kMaxWords; ++words) {
    const std::uint16_t word = reader.u16(at);
    at += 2;
    if (!reader.status().ok()) return Result::failure("the cinematic's script: " + reader.status().error);
    if (word > static_cast<std::uint16_t>(CinematicOp::End)) return Result::failure("the cinematic's script: opcode " + std::to_string(word) + " at word " + std::to_string(words) + " is not one of the game's");
    CinematicStep step;
    step.op = static_cast<CinematicOp>(word);
    if (takesArgument(step.op)) {
      step.arg = reader.u16(at);
      at += 2;
      ++words;
      if (!reader.status().ok()) return Result::failure("the cinematic's script: " + reader.status().error);
      // The game reads these as signed halfwords and uses them as indices; the flags word is unsigned.
      if (step.op != CinematicOp::SetFlags && (step.arg & 0x8000u) != 0) return Result::failure("the cinematic's script: a negative argument at word " + std::to_string(words));
    }
    script.steps.push_back(step);
    if (step.op == CinematicOp::End) return Result::success(std::move(script));
  }
  return Result::failure("the cinematic's script does not end within " + std::to_string(kMaxWords) + " words");
}

}  // namespace kamata::assets
