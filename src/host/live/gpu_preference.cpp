// Kamata (not from Fukami). Asks a hybrid-graphics machine (a laptop with an integrated and a discrete GPU) to run the game on the discrete one.
//
// NVIDIA's Optimus and AMD's PowerXpress drivers read these two exported variables from the executable that creates the process and, when they are
// non-zero, give the process the high-performance GPU instead of the integrated one. They must be in the exe's own export table: this file is listed
// in the executables' sources (src/host/CMakeLists.txt) and not in a library, whose unreferenced objects the linker may drop. The RHI's own choice of
// the adapter (rhi/d3d12/d3d12_device.cpp, high-performance by default) is the same wish asked of DXGI; these two reach the drivers that act only on
// the exe's exports. Windows-only, in the game's executables only (not in tools or tests).
// Trade-off: a driver that acts on these gives the process the discrete GPU before our code runs, so the RHI's fallback (to an adapter that can run
// the renderer, when the discrete card is too old for binding tier 3) protects that machine only for our own DXGI choice, not for what the driver forces.
#include <windows.h>

extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
