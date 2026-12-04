#pragma once
// The settings menu's pictures on the GPU (ours, docs/SETTINGS_PLAN.md 2.1, piece S3): the art the page draws with is read from the disc on a worker thread (`OverlayArt`, a few seconds), its sheets are uploaded to a
// recorder of the overlay's own when it is read, and from then on `overlay()` gives the loop the page of the open menu as an `OverlayPicture` for every picture. The page is made into calls again only when the menu's
// state changed.
//
// The read is lazy (docs/status/settings/s3-s4.md): a run that does not need the menu never decodes the art or uploads a sheet. `start` begins it (the run calls it at boot only when the first-start menu is pending, else on the
// player's first Select or F1); `poll` is called once a picture and uploads when the worker is done; a run nobody plays (a test or a shot) calls `waitAndMake`.
//
// Thread contract: everything but the worker's read is on the loop's thread.
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <stop_token>

#include "core/status.h"
#include "host/overlay_art.h"
#include "host/overlay_picture.h"
#include "host/settings_overlay.h"
#include "render/frame/menu_recorder.h"
#include "rhi/gpu.h"
#include "view/menu_calls.h"

namespace kamata::host::live {

class OverlayPictures final : public OverlaySource {
 public:
  // Nothing is read until `start`. The art of the disc at `disc` is read with `threads` threads. `overlay` (whose page is drawn) must outlive this.
  OverlayPictures(std::filesystem::path disc, unsigned threads, const SettingsOverlay& overlay) : disc_(std::move(disc)), threads_(threads), overlay_(overlay) {}
  ~OverlayPictures() override;   // the worker is asked to stop and joined

  // Starts the read on a worker (once; later calls do nothing).
  void start();
  bool started() const { return started_; }
  // Once a picture: when the worker has read the art, uploads it to `device` (once). True when the menu can be drawn; false before `start`. A failed read is said once and leaves the menu undrawn for good (`failed`).
  bool poll(rhi::Device& device);
  // Starts if need be, waits for the read and uploads (a run nobody plays). Fails with the reason when the art could not be read.
  core::Status waitAndMake(rhi::Device& device);
  bool ready() const { return recorder_.has_value(); }
  bool failed() const { return failed_; }

  std::optional<OverlayPicture> overlay() override;

 private:
  core::Status adopt(core::Outcome<std::unique_ptr<OverlayArt>> read, rhi::Device& device);

  std::filesystem::path disc_;
  unsigned threads_;
  const SettingsOverlay& overlay_;
  bool started_ = false;
  std::chrono::steady_clock::time_point startedAt_;
  std::stop_source stop_;
  std::future<core::Outcome<std::unique_ptr<OverlayArt>>> pending_;
  std::unique_ptr<OverlayArt> art_;
  std::optional<render::MenuRecorder> recorder_;   // after the art: it reads the sheets the art holds when it is made
  view::MenuCallFrame frame_;
  std::uint64_t builtRevision_ = 0;
  bool failed_ = false;
};

}  // namespace kamata::host::live
