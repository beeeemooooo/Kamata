#pragma once
// DLAA's files for a run (K9 AA2): where NVIDIA's DLSS files are for this run, asking the player and downloading them when they are missing and a player is there to ask. Nothing happens
// unless the run's anti-aliasing is DLAA: with TAA or FSR no file is looked for and no Streamline DLL is ever loaded.
#include <string>

#include "host/options.h"

namespace kamata::host::live {

// The folder to give the device (`rhi::DeviceOptions::dlssDirectory`), UTF-8, or empty when DLAA cannot run (then `note` says why, for the log; the recorder falls back to the own TAA).
// - The folder is `$KAMATA_DLSS_FOLDER` when set (a developer's own copy: nothing is asked or fetched, and the launcher's SHA-256 check of the pinned release is **skipped** for it; Streamline's own signature check, which accepts only NVIDIA-signed DLLs before any code of them runs, still runs), else `dlss` in the player's files (`RaceOptions::dlssFolder`: beside kamata.exe
//   when that folder can be written, else the per-user fallback of host/data_root.h).
// - A run played by hand with the files missing asks the player (host/live/dlss_addon.h: a yes/no dialog) and, on yes, downloads the pinned release; any other run only uses files that are there.
// Empty `note` with an empty result: DLAA was not asked for. `note` is also filled with a line to log when the files were installed.
std::string dlssDirectoryFor(const RaceOptions& options, std::string& note);

}  // namespace kamata::host::live
