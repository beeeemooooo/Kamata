#pragma once
// A `host::DemoSource` of one demo that is never replaced, for the tests that run the demo screen or the race loop over a race they hold: the race in place (and its frame builder, when the test draws), its plan, and a
// the race's sound when the test hears it. `beginNext` and `finish` leave it as it is.
#include <cstdlib>

#include "host/demo_source.h"
#include "host/frame_builder.h"
#include "host/race_session.h"
#include "host/race_sound.h"

namespace kamata::test {

class FixedDemo final : public host::DemoSource {
 public:
  FixedDemo(host::RaceSession& session, const host::DemoPlan& plan, host::FrameBuilder* frames = nullptr, host::RaceSound* sound = nullptr) : session_(session), frames_(frames), sound_(sound), plan_(plan) {}

  const host::DemoPlan& beginNext() override { return plan_; }
  void setFrameWord(std::uint32_t) override {}
  bool poll() override { return true; }
  core::Status finish() override { return core::done(); }
  const host::DemoPlan& plan() const override { return plan_; }
  host::RaceSession& session() override { return session_; }
  host::FrameBuilder& frames() override {
    if (frames_ == nullptr) std::abort();   // a test that does not draw never asks
    return *frames_;
  }
  host::RaceSound* sound() override { return sound_; }

 private:
  host::RaceSession& session_;
  host::FrameBuilder* frames_;
  host::RaceSound* sound_;
  host::DemoPlan plan_;
};

}  // namespace kamata::test
