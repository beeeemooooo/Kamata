#pragma once
// The temporal anti-aliasing's decisions for one frame, made on the CPU and apart from the GPU (docs/behaviour/render-post.md 2): which history texture is
// read, whether the history may be used at all, and where this frame's samples sit against the unjittered pixel grid. Pure: the same frame constants and
// history give the same constants, which is what V7 hashes (PLAN 7.1: the history is state in the replay, not in the clock). The jitter itself and the cut
// that clears the history are the frontend's (`FrameConstants::jitter`, `historyValid`); this file converts and carries them and detects nothing of its own.
#include <cstdint>

#include "render/frontend/command_stream.h"

namespace kamata::render {

// The two numbers that tune the resolve (docs/behaviour/render-post.md 3, "ours": nothing in the original corresponds).
struct TaaSettings {
  float feedback = 0.9f;   // the weight of the history where nothing argues against it (0 to 1 exclusive; more is smoother and slower to follow)
  float clipSigma = 1.25f; // the history is held inside the current neighbourhood's mean plus or minus this many standard deviations
};

// What the resolve carries from one frame to the next. A caller holds one per resolve chain and passes it back; the GPU side owns the two history textures
// it indexes.
struct TaaHistory {
  bool valid = false;               // the texture `resolved` holds the picture of frame `frameIndex`, of the size below
  std::uint32_t width = 0, height = 0;
  std::uint32_t frameIndex = 0;     // the frame that resolved it
  std::uint32_t resolved = 0;       // 0 or 1: the history texture it was written to, which the next resolve reads (and the other it writes)
};

// What the shader reads: root constants, eight words (the cbuffer of `shaders/taa.hlsl` lists the same fields in the same order, after the descriptor set's heap base).
struct TaaConstants {
  std::uint32_t width = 0, height = 0;  // the render size, in pixels
  std::uint32_t historyValid = 0;       // 1: the history may be blended; 0: the picture is this frame's samples as drawn
  std::uint32_t historyRead = 0;        // the history texture to read; the shader writes the other
  float jitterX = 0.0f, jitterY = 0.0f; // this frame's sample offset in pixels, x right and y down: a surface that would sit at pixel position P unjittered was drawn at P + jitter
  float feedback = 0.0f, clipSigma = 0.0f;
};

struct TaaPlan {
  TaaConstants constants;
  TaaHistory next;  // the history after this frame's resolve
};

// The frame's resolve. The history is unusable (`historyValid` 0) when it is not valid, when its size is not the frame's, when it is not the picture of the frame
// just before this one (a frame that was built and not resolved: the frontend's motion vectors span one frame, so a picture two frames old would be misplaced), or
// when the frame says the last picture must not be reused (`FrameConstants::historyValid` 0: a cut of the scene or the camera, or the first frame). The texture read
// alternates every frame, valid or not, so that the one written is never the one read.
TaaPlan planTaa(const FrameConstants& frame, const TaaHistory& history, const TaaSettings& settings);

// The value-by-value hash of the constants (V7: the same stream and history give the same resolve).
std::uint64_t hashTaaConstants(const TaaConstants& constants);

}  // namespace kamata::render
