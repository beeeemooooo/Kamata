#include "host/live/overlay_pictures.h"

#include <chrono>
#include <cstdio>

#include "ui/pc_settings/draw.h"
#include "ui/pc_settings/page.h"

namespace kamata::host::live {

OverlayPictures::~OverlayPictures() {
  stop_.request_stop();
  if (pending_.valid()) pending_.wait();
}

void OverlayPictures::start() {
  if (started_) return;
  started_ = true;
  startedAt_ = std::chrono::steady_clock::now();
  pending_ = std::async(std::launch::async, [disc = disc_, threads = threads_, token = stop_.get_token()] { return OverlayArt::make(disc, threads, token); });
}

core::Status OverlayPictures::adopt(core::Outcome<std::unique_ptr<OverlayArt>> read, rhi::Device& device) {
  if (!read.ok()) {
    failed_ = true;
    return core::failed(read.error);
  }
  art_ = std::move(read.value);
  recorder_.emplace(device, art_->art.sheets, 1);
  const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - startedAt_).count();
  std::printf("settings menu: its pictures read from the disc and uploaded in %.2f s\n", seconds);
  return core::done();
}

bool OverlayPictures::poll(rhi::Device& device) {
  if (!started_ || recorder_ || failed_ || !pending_.valid()) return recorder_.has_value();
  if (pending_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
  if (const core::Status adopted = adopt(pending_.get(), device); !adopted.ok()) std::printf("settings menu: %s (the menu cannot be shown)\n", adopted.error.c_str());
  return recorder_.has_value();
}

core::Status OverlayPictures::waitAndMake(rhi::Device& device) {
  start();
  if (recorder_) return core::done();
  if (failed_ || !pending_.valid()) return core::failed("the settings menu's pictures could not be read");
  return adopt(pending_.get(), device);
}

std::optional<OverlayPicture> OverlayPictures::overlay() {
  if (!overlay_.open() || !recorder_) return std::nullopt;
  const bool changed = builtRevision_ != overlay_.revision();
  if (changed) {   // the page's calls are made again when its state changed, and kept for the pictures between
    frame_ = view::MenuCallFrame{};
    ui::pc_settings::Canvas canvas(frame_);
    ui::pc_settings::drawPage(canvas, overlay_.view(), art_->metrics);
    builtRevision_ = overlay_.revision();
  }
  return OverlayPicture{&frame_, art_->layers.get(), &*recorder_, changed};
}

}  // namespace kamata::host::live
