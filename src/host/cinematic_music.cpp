#include "host/cinematic_music.h"

namespace kamata::host {

void CinematicMusic::onStream(view::CinematicSound event) {
  switch (event) {
    case view::CinematicSound::PrepareStream: music_.cue(MusicCue::Prepare); break;
    case view::CinematicSound::StartStream: music_.cue(MusicCue::Start); break;
    case view::CinematicSound::StopStream: music_.cue(MusicCue::Stop); break;
  }
}

}  // namespace kamata::host
