#include "render/frontend/cinematic_effects_layer.h"

namespace kamata::render {

namespace {

constexpr float kGameOne = 128.0f;                    // the chip's 0x80 is 1.0, for a colour and for an alpha
constexpr float kFlareTexel = 1.0f / 1024.0f;         // the fan's texels are in 1/16 of a texel of a 64-texel picture
constexpr float kFlareCentre = 1016.0f * kFlareTexel;   // the centre's texel (63.5)
constexpr float kFlareEdge = 8.0f * kFlareTexel;        // the middle of an edge and the corners (0.5)
constexpr float kRingEdge = 0.5f / 16.0f, kRingFar = 15.5f / 16.0f;   // the ring sprite reads texels 0.5 to 15.5 of its 16 by 16 picture (the chip's u and v words 8 and 0xF8)

// Shot 1's banner (`0x23BDA8`): the picture modulated by white at the alpha, drawn over what is under it.
void appendBanner(Layer2d& layer, const view::CinematicFrame& frame, const CinematicLayerPictures& pictures) {
  if (frame.bannerAlpha == 0 || pictures.banner == kNoTexture) return;
  Quad2d quad;
  quad.x = view::kCinematicBanner.x;
  quad.y = view::kCinematicBanner.y;
  quad.width = view::kCinematicBanner.width;
  quad.height = view::kCinematicBanner.height;
  quad.texture = pictures.banner;
  quad.colour = {1.0f, 1.0f, 1.0f, static_cast<float>(frame.bannerAlpha) / kGameOne};
  quad.blend = Blend2d::Alpha;
  layer.quads.push_back(quad);
}

// Shot 37's rings (`0x245AF8`): per ring, per particle, its four steps in the game's order, each the picture modulated by the ring's colour and alpha and added to what is under it (the chip's ALPHA 0x48).
void appendRings(Layer2d& layer, const view::CinematicFrame& frame, TextureId texture) {
  if (texture == kNoTexture) return;
  for (const view::CinematicRing& ring : frame.rings) {
    const Rgba colour{ring.colour[0] / kGameOne, ring.colour[1] / kGameOne, ring.colour[2] / kGameOne, ring.alpha / kGameOne};
    for (const view::CinematicRingParticle& particle : ring.particles) {
      for (const view::CinematicRingSprite& step : particle.steps) {
        Quad2d quad;
        quad.x = step.x0;
        quad.y = step.y0;
        quad.width = step.x1 - step.x0;
        quad.height = step.y1 - step.y0;
        quad.u0 = quad.v0 = kRingEdge;
        quad.u1 = quad.v1 = kRingFar;
        quad.texture = texture;
        quad.colour = colour;
        quad.blend = Blend2d::Additive;
        layer.quads.push_back(quad);
      }
    }
  }
}

// One picture of shot 2's flare (`0x23C728`): a fan of eight triangles about the centre, whose texels fall linearly from the centre's (63.5, 63.5) to the corners' (0.5, 0.5) in each axis. Each quadrant of the fan (two triangles
// over a square) is that one affine map, so it is one quad that reads the picture from the centre's corner to the far one; added to the picture with the fixed strength.
void appendFlare(Layer2d& layer, const view::CinematicFlareSprite& sprite, TextureId texture) {
  if (texture == kNoTexture) return;
  const Rgba colour{sprite.colour[0] / kGameOne, sprite.colour[1] / kGameOne, sprite.colour[2] / kGameOne, static_cast<float>(sprite.strength) / kGameOne};
  for (const float sx : {-1.0f, 1.0f}) {
    for (const float sy : {-1.0f, 1.0f}) {
      Quad2d quad;
      quad.x = sprite.x;
      quad.y = sprite.y;
      quad.width = sx * sprite.halfWidth;
      quad.height = sy * sprite.halfHeight;
      quad.u0 = quad.v0 = kFlareCentre;
      quad.u1 = quad.v1 = kFlareEdge;
      quad.texture = texture;
      quad.colour = colour;
      quad.blend = Blend2d::Additive;
      layer.quads.push_back(quad);
    }
  }
}

}  // namespace

void appendCinematicRings(Layer2d& layer, const view::CinematicFrame& frame, const CinematicLayerPictures& pictures) { appendRings(layer, frame, pictures.pictureOf(frame.ringPicture)); }

void appendCinematicEffects(Layer2d& layer, const view::CinematicFrame& frame, const CinematicLayerPictures& pictures) {
  appendBanner(layer, frame, pictures);
  for (const view::CinematicFlareSprite& sprite : frame.flare) appendFlare(layer, sprite, pictures.pictureOf(sprite.picture));   // (the particles of shots 13 and 36 are in the scene: `FrameInputs::cinematicParticles`)
}

}  // namespace kamata::render
