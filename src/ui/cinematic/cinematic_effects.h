#pragma once
// The arguments of the cinematic's 2D effects that are pure functions of a shot's counter (docs/behaviour/cinematic.md 4): the banner's alpha trapezoid of shot 1 (`0x23BDA8`) and shot 37's rings and their white flash
// (`0x245F10`, `0x245AF8`), which draw from the C library's `rand`. The counter is the shot's row index (`0x334EC4` as `0x235BA8` reads it, before the tick's increment).
#include <cstdint>

#include "core/library_random.h"
#include "ui/cinematic/cinematic_plan.h"
#include "view/cinematic_frame.h"

namespace kamata::ui {

inline constexpr std::uint32_t kBannerShot = 1;   // `0x235BA8`'s case 1 draws the banner, case 0x25 (shot 37) the rings
inline constexpr std::uint32_t kRingsShot = 37;
inline constexpr std::uint32_t kFlareShot = 2;     // case 2 draws the flare
inline constexpr std::uint32_t kBannerFadeInFrom = 0x78, kBannerHoldFrom = 0xB4, kBannerFadeOutFrom = 0x1A4, kBannerEnd = 0x1E0;   // `0x23BDA8`'s arguments

// `0x23BDA8`: the banner's alpha (0 to 0x80) at the counter: zero before 120, rising to 128 at 180, held to 420, falling to zero at 480.
std::uint8_t cinematicBannerAlpha(std::int32_t counter);

// `0x245F10`'s two parts at the counter. The rings draw for the first 128 counts (`0x245AF8` with the counter plus 0x3C) and the flash for the first 31; `rings` is empty and `ringFlashAlpha` 0 outside them.
// The function reseeds the stream with 0x80 first (`srand(0x80)`, so a tick's rings are the same as the last tick's; **the stream is left at the state after the draws**, which is what the next consumer sees). Each ring draw takes 6 draws from `random` for each of 32 particles of each of 9 rings: 1,728 a tick, whether or not the ring is visible. `draws` counts them.
struct CinematicRingsOut {
  std::vector<view::CinematicRing> rings;
  std::uint8_t flashAlpha = 0;
};
CinematicRingsOut cinematicRings(std::int32_t counter, const CinematicConstants& constants, core::LibraryRandomStream& random, std::uint64_t& draws);

}  // namespace kamata::ui
