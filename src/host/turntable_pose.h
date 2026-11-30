#pragma once
// The status report's new car and new engine as the renderer's facts (playtest 4, docs/formats/TURNTABLE_PATH.md, docs/behaviour/menus/status_report.md): a pure function from the tick's `Turntable` request and the
// two paths the set read to a camera and the car posed (phase 1, `0x229B38` with `0x229A38` and `0x2297D0`), or the engine posed (phase 2, `0x22A4D8` with `0x22A3D8` and `0x22A0D0`). No GPU, no disc.
#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "assets/turntable_path.h"
#include "core/vec4.h"
#include "host/menu_scene_facts.h"
#include "render/frontend/menu_floor_frame.h"
#include "view/menu_calls.h"
#include "view/view_facts.h"

namespace kamata::host {

// What a turntable set holds for its pictures: the car's path, the engine's, and the scene slot the engine's model is in.
struct MenuTurntableScene {
  assets::TurntablePath carPath, enginePath;
  std::uint32_t engineSlot = 0;
};

// A path's key at a frame: the six vectors and the scalar of a shot blended from `from` to `to` (`0x2296B8`: the fraction held at 1 for the vectors, not for the scalar).
struct TurntableKeyAt {
  std::array<core::Vec4, 6> vectors{};
  float scalar = 0.0f;
  std::uint32_t shot = 0;   // the index of the shot in its path: a change of shot is a cut of the picture (`shotCut`), the continuing shot keeps its frame history
};

// What a car's path shows at a frame (`0x229B38`): `key`, the shot playing; while the next shot overlaps it (the frame past the shot's start plus its step), `next` that shot's key and `alpha` (0 to 0x80) how much of
// `key` the game lays over it (the dissolve).
struct TurntableCarShot {
  TurntableKeyAt key;
  std::optional<TurntableKeyAt> next;
  std::int32_t alpha = 0x80;
};

// None when the frame is past the path (the game draws nothing: `0x229B38` returns at the frame count).
std::optional<TurntableCarShot> turntableCarShot(const assets::TurntablePath& path, std::int32_t frame);
// The engine's (`0x22A4D8`): the shots follow at the sum of their lengths, no overlap. None past the path.
std::optional<TurntableKeyAt> turntableEngineKey(const assets::TurntablePath& path, std::int32_t frame);

// What `turntableViewFacts` made of a tick: `posed` (the picture's facts are filled; false, with nothing touched, when the tick has no drawing request, the frame is past the path, or phase 1 has no car) and, when the
// caller gave a place for it and the tick is inside a dissolve between two car shots (O1, `0x229B38`), `overAlpha`: how much of the first shot (its facts in that place) the game lays over the picture (0 to 1; the
// game's 0 to 0x80), none outside a dissolve and once the first shot has faded out. Converts to `posed`.
struct TurntablePicture {
  bool posed = false;
  std::optional<float> overAlpha;
  std::optional<core::Mat4> sweep;       // with `posed`: the picture's sweep matrix (`turntableSweepMatrix` of its key; the second shot's in a dissolve), for `render::FrameInputs::turntableSweep`
  std::optional<core::Mat4> overSweep;   // with `overAlpha`: the first shot's (the game runs the sweep in both shots' pictures)
  explicit operator bool() const { return posed; }
};

// The turntable sweep's second matrix of a key (docs/behaviour/menus/status_report.md, "The turntable sweep"; `0x2297D0` and `0x22A0D0` with `0x2246E0` and `0x2246A0`): M is the identity turned by v5 (`0x2CA7C0`, the angles brought into
// [-pi, pi] by `0x229770`) with v4 as its last row, and the builder's matrix is the part's matrix scaled whole by 1 / scalar, then times M: for a point in the world, (world, 1) (M / scalar). The translation v4 is
// divided by the scalar too (the scale reaches the part matrix's last row, whose w is 1). A vertex's sweep coordinate is that point's x and y plus 0.5 (VU0 program 0x60).
core::Mat4 turntableSweepMatrix(const TurntableKeyAt& key);

// Fills `facts` and `floor` (both cleared first) for the tick's last `Turntable` request of a drawing phase: phase 1 the car of `shapes[0]` under the car path's camera, phase 2 the engine (`scene.engineSlot`) under the
// engine path's; both lit by `look.turntableLight`, with the key's sweep matrix in the result's `sweep`. During a dissolve `facts` is the second shot (the game draws it last: the camera block holds its camera) and, when `overFacts` is given (a heap one: the facts are
// large), it holds the first shot, with the same cut generation: the caller draws it with a frame history of its own. Without `overFacts` the picture is the second shot alone.
TurntablePicture turntableViewFacts(const view::MenuCallFrame& frame, const MenuSceneLook& look, const MenuTurntableScene& scene, std::span<const MenuCarShape> shapes, std::uint32_t cut, view::ViewFacts& facts,
                                    render::MenuFloorFrame& floor, view::ViewFacts* overFacts = nullptr);

}  // namespace kamata::host
