#include "host/rumble.h"

namespace kamata::host {

RumbleLevels rumbleOf(const sim::Pad& pad) { return {pad.channelSmall, pad.channelPeak}; }

}  // namespace kamata::host
