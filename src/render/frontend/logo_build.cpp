#include "render/frontend/logo_build.h"

#include <string>
#include <utility>

#include "core/status.h"

namespace kamata::render {

namespace {

// A y of the 448-row screen as a line of the field: a field line is two rows.
float fieldLine(float screenRow) { return screenRow * 0.5f; }

constexpr float kStreakBarUnit = 1.0f / 16.0f;   // a bar's offsets are sixteenths of a field line

// The routine 0x2B6B98(piece, x, y, colour, mode): the piece's rectangle at the place, its top left at x and at the line y / 2 - 2 of the field (the routine moves the y of the 448-row screen to the field by
// (y - 228) / 2 + 2048 and takes off the chip's 0x7900 / 16 = 1936), as wide as the piece's texels and as tall as them in lines when the mode's bit 0 is set and half as tall when it is clear; the mode's bit 1 adds
// the sprite instead of laying it over. [code: 0x2B6B98; not yet checked against a frame]
core::Outcome<LogoSprite> spriteOf(const view::LogoSprite& call, const LogoAtlasImages& atlasImages) {
  using Result = core::Outcome<LogoSprite>;
  if (call.piece >= kLogoAtlasPieceCount) return Result::failure("the logo's sprite names atlas piece " + std::to_string(call.piece) + ", and the atlas has " + std::to_string(kLogoAtlasPieceCount));
  const LogoAtlasPiece& piece = kLogoAtlasPieces[call.piece];
  LogoSprite sprite;
  sprite.image = atlasImages[call.piece];
  sprite.x0 = static_cast<float>(call.x);
  sprite.y0 = fieldLine(static_cast<float>(call.y)) - 2.0f;
  sprite.x1 = sprite.x0 + static_cast<float>(piece.width);
  sprite.y1 = sprite.y0 + static_cast<float>(piece.height) * ((call.mode & 1u) != 0 ? 1.0f : 0.5f);
  sprite.colour.red = static_cast<std::uint8_t>(call.colour & 0xFFu);
  sprite.colour.green = static_cast<std::uint8_t>((call.colour >> 8) & 0xFFu);
  sprite.colour.blue = static_cast<std::uint8_t>((call.colour >> 16) & 0xFFu);
  sprite.colour.alpha = static_cast<std::uint8_t>(call.colour >> 24);
  sprite.additive = (call.mode & 2u) != 0;
  return Result::success(sprite);
}

// A dot's streak (0x2B7F90): three thin triangles from the apex (x1, y1) to a vertical bar on x2, the bars of view::kLogoStreakBars about y2 [code, as the logo screen reads it].
void addStreak(const view::LogoStreak& streak, std::uint8_t alpha, LogoDraw& draw) {
  for (const view::LogoStreakBar& bar : view::kLogoStreakBars) {
    LogoTriangle t;
    t.x0 = streak.x1;
    t.y0 = fieldLine(streak.y1);
    t.x1 = streak.x2;
    t.y1 = fieldLine(streak.y2) + static_cast<float>(bar.top) * kStreakBarUnit;
    t.x2 = streak.x2;
    t.y2 = fieldLine(streak.y2) + static_cast<float>(bar.bottom) * kStreakBarUnit;
    t.colour = {streak.red, 0, 0, alpha};
    draw.triangles.push_back(t);
  }
}

}  // namespace

core::Outcome<LogoAtlasImages> logoAtlasImages(std::span<const assets::LogoImage> images) {
  using Result = core::Outcome<LogoAtlasImages>;
  LogoAtlasImages found{};
  for (std::size_t p = 0; p < kLogoAtlasPieceCount; ++p) {
    const LogoAtlasPiece& piece = kLogoAtlasPieces[p];
    bool have = false;
    for (std::size_t i = 0; i < images.size() && !have; ++i) {
      const assets::LogoImage& image = images[i];
      if (image.chain != kLogoAtlasChain || image.x != piece.x || image.y != piece.y) continue;
      if (image.texture.width != piece.width || image.texture.height != piece.height) {
        return Result::failure("the logo's atlas image at (" + std::to_string(piece.x) + ", " + std::to_string(piece.y) + ") is " + std::to_string(image.texture.width) + " x " + std::to_string(image.texture.height) +
                               ", and its piece is " + std::to_string(piece.width) + " x " + std::to_string(piece.height));
      }
      found[p] = static_cast<std::uint32_t>(i);
      have = true;
    }
    if (!have) return Result::failure("the logo's atlas has no image at (" + std::to_string(piece.x) + ", " + std::to_string(piece.y) + ") for piece " + std::to_string(p));
  }
  return Result::success(found);
}

core::Outcome<LogoDraw> buildLogoDraw(const view::LogoFrame& frame, const LogoAtlasImages& atlasImages) {
  using Result = core::Outcome<LogoDraw>;
  LogoDraw draw;
  const auto addSprite = [&](const view::LogoSprite& call) -> core::Status {
    auto sprite = spriteOf(call, atlasImages);
    if (!sprite.ok()) return core::failed(sprite.error);
    draw.sprites.push_back(sprite.value);
    return core::done();
  };
  switch (frame.phase) {
    case view::LogoPhase::Waiting:
    case view::LogoPhase::Ending:
      break;   // nothing is drawn: a black picture
    case view::LogoPhase::BuildUp:
      for (const view::LogoStreak& streak : frame.streaks) {
        if (streak.group >= frame.streakAlpha.size()) return Result::failure("a streak names group " + std::to_string(streak.group) + ", and the frame has alphas for " + std::to_string(frame.streakAlpha.size()));
        if (frame.streakAlpha[streak.group] != 0) addStreak(streak, frame.streakAlpha[streak.group], draw);
      }
      for (std::size_t i = 0; i < frame.parts.size(); ++i) {
        const view::LogoPart& part = frame.parts[i];
        if (part.model) {
          draw.parts[i] = {true, part.rotationX, part.translationY, part.translationZ};
          continue;
        }
        if (part.spriteCount > part.sprites.size()) return Result::failure("part " + std::to_string(i) + " has " + std::to_string(part.spriteCount) + " sprites, and a part holds " + std::to_string(part.sprites.size()));
        for (std::size_t s = 0; s < part.spriteCount; ++s) {
          if (auto status = addSprite(part.sprites[s]); !status.ok()) return Result::failure(status.error);
        }
      }
      draw.shade = static_cast<float>(frame.cover) / static_cast<float>(kLogoAlphaOne);
      if (frame.glow) draw.feedbackAlpha = frame.glowAlpha;
      if (frame.produced) {
        if (auto status = addSprite(frame.producedSprite); !status.ok()) return Result::failure(status.error);
      }
      break;
    case view::LogoPhase::Settled:
    case view::LogoPhase::FadeOut:
      for (const view::LogoDotPoint& dot : frame.dots) draw.points.push_back({dot.x, fieldLine(dot.y), {dot.red, 0, 0, static_cast<std::uint8_t>(kLogoAlphaOne)}, frame.dotFog});
      if (frame.produced) {
        if (auto status = addSprite(frame.producedSprite); !status.ok()) return Result::failure(status.error);
      }
      break;
  }
  if (!withinCapacity(draw)) {
    return Result::failure("the logo's tick has " + std::to_string(draw.triangles.size()) + " triangles, " + std::to_string(draw.sprites.size()) + " sprites and " + std::to_string(draw.points.size()) + " points, over what a draw holds");
  }
  return Result::success(std::move(draw));
}

}  // namespace kamata::render
