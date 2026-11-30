#pragma once
// Where the cinematic's music stream events go (register D899; docs/behaviour/cinematic.md 2.1, 2.3). The cinematic prepares the stream in its set-up (`PrepareStream`), starts it in the tick the stream says ready
// (`StartStream`) and stops it at the End step or the Start skip (`StopStream`). The screen says each event in the tick it happens; whoever plays sound implements this (`CinematicMusic` in a heard run, D899). A run with no sink
// plays no sound, and the stream is always ready (`CinematicFlowScreen`, D900). No audio code lives here.
#include "view/cinematic_frame.h"

namespace kamata::host {

class CinematicStreamSink {
 public:
  virtual ~CinematicStreamSink() = default;
  // Called on the thread that steps the flow, once for each event, in the order the tick said them.
  virtual void onStream(view::CinematicSound event) = 0;
};

}  // namespace kamata::host
