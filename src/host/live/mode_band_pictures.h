#pragma once
// The draw side of the menus' mode band (K8 H2): before a menu frame is drawn, the band's sheet is made the picture the frame asks for (`MenuModeBand::requestOf`), decoded and written over the sheet through
// `render::MenuRecorder::replaceSheet`, only when the request differs from the one the sheet shows. The picture is 410 KB and changes every second tick while the carousel's animation runs (frame = counter / 2, 60
// frames), so a change costs one decode (about a millisecond, measured: `stats`) and one upload, on the thread that draws: the submit thread, which already waits for the last draw's fence before it records. Not thread safe.
#include <cstdint>
#include <optional>
#include <string>

#include "host/menu_mode_band.h"
#include "render/frame/menu_recorder.h"
#include "view/menu_calls.h"

namespace kamata::host::live {

class ModeBandPictures {
 public:
  struct Stats {
    std::uint64_t requests = 0;        // changes of the request seen
    std::uint64_t writes = 0;          // pictures written over the sheet (a request the pack could not answer writes a transparent sheet)
    std::uint64_t failures = 0;        // requests the pack could not answer (an item or frame out of range; the builder draws no band for them either)
    double decodeSeconds = 0.0;        // total time of the decodes (the RLE streams and the palette to RGBA)
    double uploadSeconds = 0.0;        // total time of the writes (staging copy and GPU copy, waited for)
    double worstSeconds = 0.0;         // the longest decode plus write
    std::string summary() const;       // one line for the log
  };

  // `recorder` and `band` outlive this.
  ModeBandPictures(render::MenuRecorder& recorder, const MenuModeBand& band) : recorder_(recorder), band_(band) {}

  // Makes the band's sheet the picture `frame` names (nothing: a frame with no picture request, or the one already shown). Throws rhi::Error for a device failure.
  void sync(const view::MenuCallFrame& frame);

  const Stats& stats() const { return stats_; }

 private:
  render::MenuRecorder& recorder_;
  const MenuModeBand& band_;
  std::optional<ModeBandRequest> shown_;
  Stats stats_;
};

}  // namespace kamata::host::live
