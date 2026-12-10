#pragma once
// What the menus' offscreen pictures share (`--menus --shot`'s single and listed shots, `--jump standings`): a device with no window, an RGBA8 target of the options' size, the 2D recorder and the scene painter over them,
// and the wait for the GPU on every way out. Members are released in reverse declaration order and that order matters (the wait first, then the painter and the recorder, the target and the device last): do not reorder them.
#include <memory>
#include <optional>
#include <string>

#include "core/outcome.h"
#include "host/live/device_support.h"
#include "host/live/menu_scene_painter.h"
#include "host/menu_data.h"
#include "host/options.h"
#include "render/execute/texture_encode_device.h"
#include "host/screen_picture.h"
#include "host/steady_clock.h"
#include "render/frame/menu_recorder.h"
#include "render/menu/menu_layer.h"
#include "rhi/gpu.h"

namespace kamata::host::live {

struct MenuShotRig {
  // `waitForSets`: a picture that names a set not yet built waits for it (the deterministic pictures). `warm`: the scene's recorder is made now, at the options' size. Fails, saying why (no device, no painter).
  static core::Outcome<std::unique_ptr<MenuShotRig>> make(const RaceOptions& options, MenuData& data, bool waitForSets, bool warm);

  // What a shot made: the pixels' hash and the layer it drew (its statistics and trail record).
  struct Shot {
    std::uint64_t hash = 0;
    render::menu::MenuLayerResult built;
  };
  // Draws `picture` into the target (its layer built for the target's width), waits for the GPU and writes the target, at its own size, as a PNG at `path`. Fails with the stage's message.
  core::Outcome<Shot> shoot(const MenuScenePicture& picture, const std::string& path);

  // The path of one of a series of shots: `out` without its ".png" (when it ends so), then "-", `name` and ".png" (`--out f.png` and the tick 12 give `f-12.png`).
  static std::string seriesPath(const std::string& out, const std::string& name);

  std::unique_ptr<render::DeviceTextureEncoder> textureEncoder;   // (--texture-compression on; before the painter, which keeps a pointer)
  std::unique_ptr<rhi::Device> device;
  std::shared_ptr<rhi::Texture> target;
  SteadyClock clock;
  std::optional<render::MenuRecorder> recorder;
  std::unique_ptr<MenuScenePainter> painter;
  std::optional<FlushOnExit> flush;
};

}  // namespace kamata::host::live
