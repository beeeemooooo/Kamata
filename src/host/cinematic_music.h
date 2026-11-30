#pragma once
// The cinematic's side of its music (register D886): the seam's three events (`CinematicStreamSink`, docs/behaviour/cinematic.md 2.1) as the cues the flow's music takes. The one file pair that reads the screen's
// event type and touches the music, so the music itself (`FlowMusic`) includes no view header. No state of its own.
#include "host/cinematic_stream.h"
#include "host/flow_music.h"

namespace kamata::host {

class CinematicMusic final : public CinematicStreamSink {
 public:
  // `music` outlives this object.
  explicit CinematicMusic(FlowMusic& music) : music_(music) {}

  void onStream(view::CinematicSound event) override;

 private:
  FlowMusic& music_;
};

}  // namespace kamata::host
