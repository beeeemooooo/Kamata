// Shared by the picture resolve's C++ and its HLSL. Macros only, so both languages can include it.
#pragma once
#define PICTURE_LAYER_ROWS 448.0     // the box resample's screen (`kGameScreenRows`; checked in picture_resolve.cpp)
#define PICTURE_SHOWN_ROWS 480.0     // a 640-wide screen is shown as this many rows of the output (`kGameScreenShownRows`)
#define PICTURE_MAX_BOX_TAPS 8       // `kMaxBoxTaps`
#define PICTURE_WIDTH 640.0          // the screen's width (`kGameScreenColumns`)
