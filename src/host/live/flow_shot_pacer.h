#pragma once
// `--flow-shots T1,T2,...` (a hidden flow): the window's picture after each listed flow tick, read from the swap chain's buffer after the picture is recorded and before it is shown, and written to
// `<--out stem>-<tick>.png`. A pacer over the window's presenter, so that the loop and its sink are the window's own: the picture is exactly what the window would show. One picture a tick needs `--rate 60`
// (a faster rate draws a tick's picture more than once; the first one after the tick is written). A picture that steps several ticks writes the listed ticks it passed as one picture, named by its own tick.
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "render/present/presenter.h"
#include "rhi/gpu.h"

namespace kamata::host::live {

class FlowShotPacer final : public render::FramePacer {
 public:
  // `ticks()` is the flow's tick count when a picture is handed over (the picture after tick N is written as N). The presenter and the device must outlive the pacer.
  FlowShotPacer(render::Presenter& inner, rhi::Device& device, const std::vector<std::uint64_t>& listed, std::string out, std::function<std::uint64_t()> ticks)
      : inner_(inner), device_(device), left_(listed.begin(), listed.end()), out_(std::move(out)), ticks_(std::move(ticks)) {}

  render::FrameTiming beginFrame() override { return inner_.beginFrame(); }
  void endFrame() override;
  void resume() override { inner_.resume(); }

  // The listed ticks no picture was written for (the run ended first): a failure of the run.
  const std::set<std::uint64_t>& left() const { return left_; }
  // The first failure to read or write a picture (empty: none); the picture goes on to the window all the same.
  const std::string& error() const { return error_; }

 private:
  render::Presenter& inner_;
  rhi::Device& device_;
  std::set<std::uint64_t> left_;
  std::string out_;
  std::function<std::uint64_t()> ticks_;
  std::string error_;
};

}  // namespace kamata::host::live
